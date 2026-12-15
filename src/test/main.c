#include "bench.h"

proto_tx_t s_tx;
proto_rx_t s_rx;
rx_verifier_t s_rx_ver;

static void rx_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "Rx Task started on Core %d", xPortGetCoreID());

    int64_t last_rx_us = esp_timer_get_time();
    int64_t last_yield_us = last_rx_us;

    while (true) {
        bool got_frame = proto_rx_poll_once(&s_rx, 5000U);
        int64_t now = esp_timer_get_time();

        if (got_frame) last_rx_us = now;

        // Let the idle task run during gaps and sustained transfers.
        if (now - last_rx_us >= 20000LL || now - last_yield_us >= 1200000LL) {
            vTaskDelay(1);
            last_yield_us = esp_timer_get_time();
        }
    }
}

static void print_telemetry(int64_t elapsed_us, uint32_t blocks, proto_tx_stats_t previous)
{
    const adapt_profile_t *prof = adapt_get_profile(s_tx.adapt.level);
    uint64_t acks = s_tx.stats.frames_acked - previous.frames_acked;
    uint64_t retries = s_tx.stats.retransmissions - previous.retransmissions;
    double mbps = blocks * 8.0 * BENCH_BLOCK_SIZE / elapsed_us;
    double retx_pct = 100.0 * retries / (acks + retries);

    ESP_LOGI(TAG,
             "[%s | %s max=%uB] Inst: %.3f Mbps | Retx: %.2f%% | "
             "OK_Blocks: %" PRIu32 " | IntegrityErr: %" PRIu32 " | CRC_Err(H/P): %" PRIu64 "/%" PRIu64 " | "
             "Adapt(Up/Dn/Loss): %" PRIu32 "/%" PRIu32 "/%" PRIu32 " | RX_aborts: %" PRIu64,
             s_tx.adapt.state == ADAPT_CONNECTED ? "CONNECTED" : "LINK_DOWN",
             prof->name,
             (unsigned)prof->max_payload,
             mbps,
             retx_pct,
             s_rx_ver.blocks_verified_ok,
             s_rx_ver.blocks_verified_err,
             s_rx.stats.hdr_crc_errors,
             s_rx.stats.payload_crc_errors,
             s_tx.adapt.level_up_count,
             s_tx.adapt.level_down_count,
             s_tx.adapt.link_loss_count,
             s_rx.stats.payload_timeouts);
}

static void reconnect(void)
{
    int64_t last_report = esp_timer_get_time();
    adapt_reset_to_link_down(&s_tx.adapt);
    while (!proto_tx_sync_session(&s_tx)) {
        vTaskDelay(pdMS_TO_TICKS(50));
        int64_t now = esp_timer_get_time();
        if (now - last_report >= TELEMETRY_INTERVAL_US) {
            ESP_LOGW(TAG, "[LINK_DOWN] Waiting for DATA and CLK");
            last_report = now;
        }
    }
    ESP_LOGI(TAG, "Link ESTABLISHED at %s", adapt_get_profile(s_tx.adapt.level)->name);
}

static void tx_task(void *arg)
{
    (void)arg;
    ESP_LOGI(TAG, "Tx Task started on Core %d", xPortGetCoreID());

    static uint8_t block_buf[BENCH_BLOCK_SIZE];
    uint16_t block_id = 0;
    reconnect();
    while (!test_hust()) reconnect();
    while (!test_sizes(block_buf, &block_id)) reconnect();

    int64_t last_yield_us = esp_timer_get_time();
    int64_t start = last_yield_us;
    uint32_t first_block = s_rx_ver.blocks_verified_ok;
    proto_tx_stats_t previous = s_tx.stats;

    while (true) {
        fill_binary_block(block_buf, sizeof(block_buf), block_id);
        if (proto_tx_send_buffer(&s_tx, block_buf, sizeof(block_buf)) != sizeof(block_buf)) {
            // Replay the same block after reconnect.
            reconnect();
        } else {
            block_id++;
            int64_t now = esp_timer_get_time();
            if (now - last_yield_us >= 300000LL) {
                vTaskDelay(1);
                last_yield_us = esp_timer_get_time();
            }
            if (now - start < TELEMETRY_INTERVAL_US) continue;
            print_telemetry(now - start, s_rx_ver.blocks_verified_ok - first_block, previous);
        }
        start = esp_timer_get_time();
        first_block = s_rx_ver.blocks_verified_ok;
        previous = s_tx.stats;
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "ESP32 two-wire link: L2 ternary / DDR fallback");

    proto_tx_init(&s_tx, PHY_TX_DATA_PIN, PHY_TX_CLK_PIN);
    proto_rx_init(&s_rx, PHY_RX_DATA_PIN, PHY_RX_CLK_PIN, on_rx_frame, &s_rx_ver);

    run_boot_wiring_check();

    // Pin Rx on Core 1 and Tx on Core 0 (separate CPU cores, zero shared-RAM signaling)
    xTaskCreatePinnedToCore(rx_task, "rx_task", 4096, NULL, 6, NULL, 1);
    vTaskDelay(pdMS_TO_TICKS(20));
    xTaskCreatePinnedToCore(tx_task, "tx_task", 4096, NULL, 6, NULL, 0);
}
