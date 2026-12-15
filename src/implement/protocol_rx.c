#include "frame.h"

static void IRAM_ATTR rx_send_ack_nack(proto_rx_t *rx, proto_type_t ack_type,
                                       uint8_t seq, uint8_t tx_speed_level)
{
    uint8_t ack_level = adapt_get_ack_level(tx_speed_level);
    const adapt_profile_t *ack_prof = adapt_get_profile(ack_level);

    uint8_t sync_bytes[2] = { PROTO_PREAMBLE, PROTO_SYNC };
    uint8_t body[PROTO_ACK_BODY_LEN];
    body[0] = make_ctrl(ack_type, ack_level);
    body[1] = seq;
    body[2] = proto_crc8(body, 2U);

    // Wait turnaround guard so Tx is guaranteed in INPUT mode
    esp_rom_delay_us(ack_prof->timing.turnaround_us);

    phy_bus_acquire(&rx->bus);
    phy_enter_critical(&rx->bus);
    phy_tx_bytes(&rx->bus, sync_bytes, sizeof(sync_bytes), &ack_prof->timing);
    esp_rom_delay_us(PROTO_SECTION_GAP_US);
    phy_tx_bytes(&rx->bus, body, sizeof(body), &ack_prof->timing);
    phy_bus_release(&rx->bus);
    phy_exit_critical(&rx->bus);
}

bool IRAM_ATTR proto_rx_poll_once(proto_rx_t *rx, uint32_t hunt_timeout_us)
{
    uint32_t clk_state = 0;
    if (!phy_rx_hunt_sync(&rx->bus, PROTO_SYNC_WORD, hunt_timeout_us, &clk_state)) {
        return false;
    }

    const phy_timing_t hdr_timing = { .bit_timeout_us = 1000 };

    // Enter one continuous critical section from header through payload+CRC32
    phy_enter_critical(&rx->bus);

    uint8_t *hdr = rx->rx_buf;
    if (!phy_rx_bytes(&rx->bus, hdr, PROTO_HEADER_LEN, &clk_state, &hdr_timing, false)) {
        phy_exit_critical(&rx->bus);
        rx->stats.payload_timeouts++;
        return false;
    }

    proto_type_t type = ctrl_get_type(hdr[0]);
    uint8_t speed_level = ctrl_get_speed(hdr[0]);
    uint8_t seq = hdr[1];
    uint16_t payload_len = (uint16_t)hdr[2] | ((uint16_t)hdr[3] << 8);

    if (proto_crc8(hdr, 4U) != hdr[4] || speed_level >= ADAPT_NUM_LEVELS || payload_len > PROTO_MAX_PAYLOAD ||
        (type != PROTO_TYPE_DATA && type != PROTO_TYPE_PROBE)) {
        phy_exit_critical(&rx->bus);
        rx->stats.hdr_crc_errors++;
        phy_wait_line_idle(&rx->bus, 25U, 15000U);
        return false;
    }

    const adapt_profile_t *prof = adapt_get_profile(speed_level);
    size_t body_len = (size_t)payload_len + PROTO_CRC32_LEN;

    uint8_t *body = &rx->rx_buf[PROTO_HEADER_LEN];
    bool rx_ok = speed_level == TERNARY_LEVEL
        ? ternary_receive(body, body_len)
        : phy_rx_bytes(&rx->bus, body, body_len, &clk_state, &prof->timing, false);
    phy_exit_critical(&rx->bus);

    if (!rx_ok) {
        rx->stats.payload_timeouts++;
        if (speed_level == TERNARY_LEVEL) phy_wait_line_idle(&rx->bus, 25U, 15000U);
        return false;
    }

    // Verify full-frame CRC32
    size_t crc_off = PROTO_HEADER_LEN + (size_t)payload_len;
    uint32_t rx_crc32 = (uint32_t)rx->rx_buf[crc_off + 0] |
                        ((uint32_t)rx->rx_buf[crc_off + 1] << 8) |
                        ((uint32_t)rx->rx_buf[crc_off + 2] << 16) |
                        ((uint32_t)rx->rx_buf[crc_off + 3] << 24);
    uint32_t calc_crc32 = esp_rom_crc32_le(0U, rx->rx_buf, PROTO_HEADER_LEN + (size_t)payload_len);

    if (rx_crc32 != calc_crc32) {
        rx->stats.payload_crc_errors++;
        rx_send_ack_nack(rx, PROTO_TYPE_NACK, seq, speed_level);
        return false;
    }

    if (type == PROTO_TYPE_PROBE) {
        rx->expected_seq = seq;
        rx->has_synced_once = true;
        if (rx->on_rx != NULL) {
            rx->on_rx(PROTO_TYPE_PROBE, seq, NULL, 0, speed_level, rx->user_ctx);
        }
        rx_send_ack_nack(rx, PROTO_TYPE_ACK, seq, speed_level);
        return true;
    }

    if (!rx->has_synced_once) {
        rx->expected_seq = seq;
        rx->has_synced_once = true;
    }

    if (seq == rx->expected_seq) {
        rx->expected_seq++;
        if (rx->on_rx != NULL) {
            rx->on_rx(type, seq, &rx->rx_buf[PROTO_HEADER_LEN], payload_len, speed_level, rx->user_ctx);
        }
        rx_send_ack_nack(rx, PROTO_TYPE_ACK, seq, speed_level);
    } else if (seq == (uint8_t)(rx->expected_seq - 1U)) {
        // Duplicate frame (previous ACK was lost) -> re-ACK without double delivery
        rx->stats.dup_frames++;
        rx_send_ack_nack(rx, PROTO_TYPE_ACK, seq, speed_level);
    } else {
        // Out-of-order seq -> request retransmit
        rx_send_ack_nack(rx, PROTO_TYPE_NACK, rx->expected_seq, speed_level);
    }

    return true;
}
