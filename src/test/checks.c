#include "bench.h"

static uint8_t probe(bool data, bool clk)
{
    uint32_t pins = (data ? s_tx.bus.data_mask : 0) | (clk ? s_tx.bus.clk_mask : 0);
    REG_WRITE(GPIO_OUT_W1TC_REG, s_tx.bus.both_mask);
    REG_WRITE(GPIO_OUT_W1TS_REG, pins);
    vTaskDelay(pdMS_TO_TICKS(2));
    return (REG_READ(GPIO_IN_REG) >> PHY_RX_DATA_PIN) & 3U;
}

void run_boot_wiring_check(void)
{
    ESP_LOGI(TAG, "Step 1 Wiring Check: TX(DATA=GPIO%d, CLK=GPIO%d) <-> RX(DATA=GPIO%d, CLK=GPIO%d)",
             PHY_TX_DATA_PIN, PHY_TX_CLK_PIN, PHY_RX_DATA_PIN, PHY_RX_CLK_PIN);

    phy_bus_acquire(&s_tx.bus);
    phy_bus_release(&s_rx.bus);

    uint8_t rx_d1c0 = probe(true, false);
    uint8_t rx_d0c1 = probe(false, true);
    uint8_t rx_d1c1 = probe(true, true);
    uint8_t rx_d0c0 = probe(false, false);

    ESP_LOGI(TAG, "Wiring probe raw RX(bit0=DATA,bit1=CLK): [10]->0x%x [01]->0x%x [11]->0x%x [00]->0x%x",
             rx_d1c0, rx_d0c1, rx_d1c1, rx_d0c0);

    if (rx_d1c0 == 0x1U && rx_d0c1 == 0x2U && rx_d1c1 == 0x3U && rx_d0c0 == 0x0U) {
        ESP_LOGI(TAG, "Wiring Check PASSED: Physical 2-wire connection detected.");
    } else if (rx_d1c0 == 0x2U && rx_d0c1 == 0x1U) {
        ESP_LOGE(TAG, "Wiring Check FAILED: DATA & CLK wires are SWAPPED! Fix: GPIO%d<->GPIO%d, GPIO%d<->GPIO%d.",
                 PHY_TX_DATA_PIN, PHY_RX_DATA_PIN, PHY_TX_CLK_PIN, PHY_RX_CLK_PIN);
    } else {
        if ((rx_d1c0 & 0x1U) == 0) {
            ESP_LOGW(TAG, "DATA wire (GPIO%d <-> GPIO%d) not detected (reads 0).", PHY_TX_DATA_PIN, PHY_RX_DATA_PIN);
        }
        if ((rx_d0c1 & 0x2U) == 0) {
            ESP_LOGW(TAG, "CLK wire (GPIO%d <-> GPIO%d) not detected (reads 0).", PHY_TX_CLK_PIN, PHY_RX_CLK_PIN);
        }
        ESP_LOGW(TAG, "Waiting in auto-probe until wires are connected...");
    }
}

bool test_hust(void)
{
    const uint8_t hust[] = { 'H', 'U', 'S', 'T' };
    int64_t start = esp_timer_get_time();
    uint32_t before = s_rx_ver.hust_ok_count;

    for (uint32_t i = 0; i < HUST_TEST_COUNT; i++) {
        if (proto_tx_send_buffer(&s_tx, hust, sizeof(hust)) != sizeof(hust)) return false;
        if ((i & 0xFFU) == 0xFFU) vTaskDelay(1);
    }

    int64_t elapsed = esp_timer_get_time() - start;
    uint32_t received = s_rx_ver.hust_ok_count - before;
    if (received != HUST_TEST_COUNT) ESP_LOGE(TAG, "Unexpected RX count");
    ESP_LOGI(TAG, "Phase 1 DONE: RX %" PRIu32 "/%u HUST in %.2f ms, %.3f Mbps",
             received, HUST_TEST_COUNT, elapsed / 1000.0, received * 32.0 / elapsed);
    return true;
}

bool test_sizes(uint8_t *block, uint16_t *id)
{
    static const uint16_t sizes[] = { 9, 63, 255, 513, 1025, 2048 };
    uint32_t before = s_rx_ver.blocks_verified_ok;

    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        uint16_t len = sizes[i];
        fill_binary_block(block, len, (*id)++);
        if (proto_tx_send_buffer(&s_tx, block, len) != len) {
            ESP_LOGW(TAG, "Phase 2 interrupted at %u bytes", (unsigned)len);
            return false;
        }
    }

    if (s_rx_ver.blocks_verified_ok - before != sizeof(sizes) / sizeof(sizes[0])) {
        ESP_LOGE(TAG, "Unexpected number of verified blocks");
    }
    ESP_LOGI(TAG, "Phase 2 DONE: OK_Blocks=%" PRIu32 ", Err=%" PRIu32,
             s_rx_ver.blocks_verified_ok, s_rx_ver.blocks_verified_err);
    return true;
}
