#include "frame.h"
#include <string.h>

uint8_t IRAM_ATTR proto_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc << 1) ^ ((crc & 0x80) ? 0x07 : 0);
    }
    return crc;
}

void proto_tx_init(proto_tx_t *tx, uint8_t data_pin, uint8_t clk_pin)
{
    memset(tx, 0, sizeof(*tx));
    phy_init_bus(&tx->bus, data_pin, clk_pin);
    phy_bus_acquire(&tx->bus);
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

// Both DATA and replies start with the same sync word and gap.
void IRAM_ATTR send_header(phy_bus_t *bus, const uint8_t *header, size_t len,
                           const phy_timing_t *timing)
{
    const uint8_t sync[] = { PROTO_PREAMBLE, PROTO_SYNC };
    phy_tx_bytes(bus, sync, sizeof(sync), timing);
    esp_rom_delay_us(PROTO_SECTION_GAP_US);
    phy_tx_bytes(bus, header, len, timing);
}

static tx_frame_res_t IRAM_ATTR read_ack(phy_bus_t *bus, const adapt_profile_t *profile, uint8_t seq)
{
    uint32_t phase;
    if (!phy_rx_hunt_sync(bus, PROTO_SYNC_WORD, profile->ack_timeout_us, &phase))
        return TX_FRAME_TIMEOUT;

    const phy_timing_t *ack = adapt_ack_timing(profile->level);
    uint8_t reply[PROTO_ACK_BODY_LEN];
    portENTER_CRITICAL(&bus->spinlock);
    bool ok = phy_rx_bytes(bus, reply, sizeof(reply), phase, ack->bit_timeout_us);
    portEXIT_CRITICAL(&bus->spinlock);
    esp_rom_delay_us(ack->turnaround_us);

    if (!ok || proto_crc8(reply, 2) != reply[2]) return TX_FRAME_TIMEOUT;
    proto_type_t type = reply[0] >> 4;
    if (type == PROTO_TYPE_NACK) return TX_FRAME_NACKED;
    return type == PROTO_TYPE_ACK && reply[1] == seq ? TX_FRAME_ACKED : TX_FRAME_TIMEOUT;
}

tx_frame_res_t IRAM_ATTR send_frame(proto_tx_t *tx, proto_type_t type, uint8_t seq,
                                    const uint8_t *payload, uint16_t len)
{
    static DRAM_ATTR const phy_timing_t header = { 12, 26, false, 4, 45 };
    const adapt_profile_t *profile = adapt_get_profile(tx->adapt.level);
    const phy_timing_t *control = profile->level == ADAPT_SAFE ? &profile->timing : &header;

    // Header: CTRL, SEQ, little-endian length, CRC8.
    uint8_t *hdr = tx->tx_buf;
    uint8_t *body = hdr + PROTO_HEADER_LEN;
    hdr[0] = make_ctrl(type, profile->level);
    hdr[1] = seq;
    hdr[2] = len;
    hdr[3] = len >> 8;
    hdr[4] = proto_crc8(hdr, 4);
    memcpy(body, payload, len);
    uint32_t crc = esp_rom_crc32_le(0, hdr, PROTO_HEADER_LEN + len);
    for (unsigned i = 0; i < PROTO_CRC32_LEN; i++) body[len + i] = crc >> (8 * i);

    phy_bus_acquire(&tx->bus);
    portENTER_CRITICAL(&tx->bus.spinlock);
    send_header(&tx->bus, hdr, PROTO_HEADER_LEN, control);
    esp_rom_delay_us(PROTO_SECTION_GAP_US);
    if (profile->level == ADAPT_TURBO)
        ternary_send(body, len + PROTO_CRC32_LEN);
    else
        phy_tx_bytes(&tx->bus, body, len + PROTO_CRC32_LEN, &profile->timing);
    phy_bus_release(&tx->bus);
    portEXIT_CRITICAL(&tx->bus.spinlock);
    return read_ack(&tx->bus, profile, seq);
}
