#include "frame.h"

static void IRAM_ATTR send_reply(phy_bus_t *bus, proto_type_t type, uint8_t seq, uint8_t level)
{
    const phy_timing_t *ack = adapt_ack_timing(level);
    uint8_t reply[PROTO_ACK_BODY_LEN] = { make_ctrl(type, level), seq };
    reply[2] = proto_crc8(reply, 2);

    esp_rom_delay_us(ack->turnaround_us);
    phy_bus_acquire(bus);
    portENTER_CRITICAL(&bus->spinlock);
    send_header(bus, reply, sizeof(reply), ack);
    phy_bus_release(bus);
    portEXIT_CRITICAL(&bus->spinlock);
}

bool IRAM_ATTR proto_rx_poll_once(proto_rx_t *rx, uint32_t hunt_timeout_us)
{
    phy_bus_t *bus = &rx->bus;
    uint32_t phase;
    if (!phy_rx_hunt_sync(bus, PROTO_SYNC_WORD, hunt_timeout_us, &phase)) return false;

    // Keep the header and body in one critical section.
    uint8_t *hdr = rx->rx_buf;
    uint8_t *body = hdr + PROTO_HEADER_LEN;
    portENTER_CRITICAL(&bus->spinlock);
    if (!phy_rx_bytes(bus, hdr, PROTO_HEADER_LEN, phase, 1000)) {
        portEXIT_CRITICAL(&bus->spinlock);
        rx->stats.payload_timeouts++;
        return false;
    }

    proto_type_t type = hdr[0] >> 4;
    uint8_t level = hdr[0] & 0x0f;
    uint8_t seq = hdr[1];
    uint16_t len = hdr[2] | (hdr[3] << 8);
    if (proto_crc8(hdr, 4) != hdr[4] || level >= ADAPT_NUM_LEVELS || len > PROTO_MAX_PAYLOAD ||
        (type != PROTO_TYPE_DATA && type != PROTO_TYPE_PROBE)) {
        portEXIT_CRITICAL(&bus->spinlock);
        rx->stats.hdr_crc_errors++;
        phy_wait_line_idle(bus, 25, 15000);
        return false;
    }

    size_t size = len + PROTO_CRC32_LEN;
    bool ok = level == ADAPT_TURBO
        ? ternary_receive(body, size)
        : phy_rx_bytes(bus, body, size, phase, adapt_get_profile(level)->timing.bit_timeout_us);
    portEXIT_CRITICAL(&bus->spinlock);
    if (!ok) {
        rx->stats.payload_timeouts++;
        if (level == ADAPT_TURBO) phy_wait_line_idle(bus, 25, 15000);
        return false;
    }

    uint32_t crc = esp_rom_crc32_le(0, hdr, PROTO_HEADER_LEN + len);
    for (unsigned i = 0; i < PROTO_CRC32_LEN; i++) {
        if (body[len + i] != (uint8_t)(crc >> (8 * i))) {
            rx->stats.payload_crc_errors++;
            send_reply(bus, PROTO_TYPE_NACK, seq, level);
            return false;
        }
    }

    // A probe starts a session without consuming a sequence number.
    if (type == PROTO_TYPE_PROBE) {
        rx->expected_seq = seq;
        if (rx->on_rx) rx->on_rx(type, seq, NULL, 0, level, rx->user_ctx);
    } else if (!rx->has_synced_once || seq == rx->expected_seq) {
        rx->expected_seq = seq + 1;
        if (rx->on_rx) rx->on_rx(type, seq, body, len, level, rx->user_ctx);
    } else if (seq == (uint8_t)(rx->expected_seq - 1)) {
        rx->stats.dup_frames++;  // Repeat the ACK without delivering twice.
    } else {
        send_reply(bus, PROTO_TYPE_NACK, rx->expected_seq, level);
        return true;
    }
    rx->has_synced_once = true;
    send_reply(bus, PROTO_TYPE_ACK, seq, level);
    return true;
}
