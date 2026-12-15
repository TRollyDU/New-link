#include "frame.h"
#include <string.h>

uint8_t IRAM_ATTR proto_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0x00U;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int b = 0; b < 8; ++b) {
            if (crc & 0x80U) {
                crc = (uint8_t)((crc << 1) ^ 0x07U);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

void proto_tx_init(proto_tx_t *tx, uint8_t data_pin, uint8_t clk_pin)
{
    memset(tx, 0, sizeof(*tx));
    phy_init_bus(&tx->bus, data_pin, clk_pin);
    phy_bus_acquire(&tx->bus);
    adapt_init(&tx->adapt);
    ternary_init();
}

void proto_rx_init(proto_rx_t *rx, uint8_t data_pin, uint8_t clk_pin,
                   proto_rx_cb_t on_rx, void *user_ctx)
{
    memset(rx, 0, sizeof(*rx));
    phy_init_bus(&rx->bus, data_pin, clk_pin);
    phy_bus_release(&rx->bus);
    rx->on_rx = on_rx;
    rx->user_ctx = user_ctx;
}

tx_frame_res_t IRAM_ATTR send_frame(proto_tx_t *tx, proto_type_t type, uint8_t seq,
                                     const uint8_t *payload, uint16_t len)
{
    const adapt_profile_t *prof = adapt_current_profile(&tx->adapt);

    // Build frame: [PREAMBLE, SYNC, CTRL, SEQ, LEN_L, LEN_H, HDR_CRC8, PAYLOAD..., CRC32(4)]
    uint8_t *f = tx->tx_buf;
    f[0] = PROTO_PREAMBLE;
    f[1] = PROTO_SYNC;
    f[2] = make_ctrl(type, prof->level);
    f[3] = seq;
    f[4] = (uint8_t)(len & 0xFFU);
    f[5] = (uint8_t)((len >> 8) & 0xFFU);
    f[6] = proto_crc8(&f[2], 4U);

    memcpy(&f[7], payload, len);

    uint32_t crc32 = esp_rom_crc32_le(0U, &f[2], PROTO_HEADER_LEN + (size_t)len);
    size_t crc_off = 2U + PROTO_HEADER_LEN + (size_t)len;
    f[crc_off + 0] = (uint8_t)(crc32 & 0xFFU);
    f[crc_off + 1] = (uint8_t)((crc32 >> 8) & 0xFFU);
    f[crc_off + 2] = (uint8_t)((crc32 >> 16) & 0xFFU);
    f[crc_off + 3] = (uint8_t)((crc32 >> 24) & 0xFFU);

    // Acquire bus and transmit entire frame inside a single critical section
    phy_bus_acquire(&tx->bus);
    phy_enter_critical(&tx->bus);
    // Keep the control fields within the receiver's sync-hunt timing budget.
    static DRAM_ATTR const phy_timing_t header = { 12, 26, false, 4, 45 };
    const phy_timing_t *control = prof->level == ADAPT_SAFE ? &prof->timing : &header;
    phy_tx_bytes(&tx->bus, &f[0], 2U, control);
    esp_rom_delay_us(PROTO_SECTION_GAP_US);
    phy_tx_bytes(&tx->bus, &f[2], PROTO_HEADER_LEN, control);
    esp_rom_delay_us(PROTO_SECTION_GAP_US);
    if (prof->level == ADAPT_TURBO) {
        ternary_send(&f[7], (size_t)len + PROTO_CRC32_LEN);
    } else {
        phy_tx_bytes(&tx->bus, &f[7], (size_t)len + PROTO_CRC32_LEN, &prof->timing);
    }
    phy_bus_release(&tx->bus);
    phy_exit_critical(&tx->bus);

    uint32_t clk_state = 0;
    uint8_t ack_body[PROTO_ACK_BODY_LEN];
    tx_frame_res_t res = TX_FRAME_TIMEOUT;

    if (phy_rx_hunt_sync(&tx->bus, PROTO_SYNC_WORD, prof->ack_timeout_us, &clk_state)) {
        const phy_timing_t *ack = adapt_ack_timing(prof->level);
        if (phy_rx_bytes(&tx->bus, ack_body, PROTO_ACK_BODY_LEN, &clk_state, ack, true)) {
            uint8_t calc_crc = proto_crc8(ack_body, 2U);
            if (calc_crc == ack_body[2]) {
                proto_type_t rtype = ctrl_get_type(ack_body[0]);
                uint8_t rseq = ack_body[1];
                if (rtype == PROTO_TYPE_ACK && rseq == seq) {
                    res = TX_FRAME_ACKED;
                } else if (rtype == PROTO_TYPE_NACK) {
                    res = TX_FRAME_NACKED;
                }
            }
        }
        // Wait turnaround guard before Tx re-acquires bus
        esp_rom_delay_us(ack->turnaround_us);
    }

    return res;
}
