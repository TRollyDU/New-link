#pragma once

#include "protocol.h"
#include "ternary.h"

// CTRL stores the frame type in the upper nibble and speed in the lower.
static inline uint8_t make_ctrl(proto_type_t type, uint8_t level)
{
    return (type << 4) | level;
}

typedef enum { TX_FRAME_ACKED, TX_FRAME_NACKED, TX_FRAME_TIMEOUT } tx_frame_res_t;

void send_header(phy_bus_t *bus, const uint8_t *header, size_t len, const phy_timing_t *timing);
tx_frame_res_t send_frame(proto_tx_t *tx, proto_type_t type, uint8_t seq,
                          const uint8_t *payload, uint16_t len);
