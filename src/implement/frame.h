#pragma once

#include "protocol.h"
#include "ternary.h"

static inline uint8_t make_ctrl(proto_type_t type, uint8_t speed_level)
{
    return (uint8_t)(((uint8_t)type << 4) | (speed_level & 0x0FU));
}

static inline proto_type_t ctrl_get_type(uint8_t ctrl)
{
    return (proto_type_t)((ctrl >> 4) & 0x0FU);
}

static inline uint8_t ctrl_get_speed(uint8_t ctrl)
{
    return (uint8_t)(ctrl & 0x0FU);
}

typedef enum {
    TX_FRAME_ACKED = 0,
    TX_FRAME_NACKED,
    TX_FRAME_TIMEOUT,
} tx_frame_res_t;

tx_frame_res_t send_frame(proto_tx_t *tx, proto_type_t type, uint8_t seq,
                          const uint8_t *payload, uint16_t len);
