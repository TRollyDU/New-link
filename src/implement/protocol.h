#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "adapt.h"
#include "phy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PROTO_PREAMBLE        0x55U
#define PROTO_SYNC            0xA5U
#define PROTO_SYNC_WORD       0x55A5U
#define PROTO_MAX_PAYLOAD     1024U
#define PROTO_HEADER_LEN      5U    // CTRL(1) + SEQ(1) + LEN(2) + HDR_CRC8(1)
#define PROTO_CRC32_LEN       4U
#define PROTO_ACK_BODY_LEN    3U    // CTRL(1) + SEQ(1) + CRC8(1)
#define PROTO_MAX_RETRIES     5U
#define PROTO_SECTION_GAP_US  2U

typedef enum {
    PROTO_TYPE_DATA  = 0x1U,
    PROTO_TYPE_PROBE = 0x2U,   // Link calibration / session sync probe (idempotent)
    PROTO_TYPE_ACK   = 0x3U,
    PROTO_TYPE_NACK  = 0x4U,
} proto_type_t;

typedef struct {
    uint64_t frames_acked;
    uint64_t retransmissions;
} proto_tx_stats_t;

typedef struct {
    uint64_t dup_frames;
    uint64_t hdr_crc_errors;
    uint64_t payload_crc_errors;
    uint64_t payload_timeouts;
} proto_rx_stats_t;

typedef void (*proto_rx_cb_t)(proto_type_t type, uint8_t seq,
                              const uint8_t *payload, uint16_t len,
                              uint8_t speed_level, void *user_ctx);

typedef struct {
    phy_bus_t bus;
    adapt_ctx_t adapt;
    uint8_t next_seq;
    proto_tx_stats_t stats;
    uint8_t tx_buf[2U + PROTO_HEADER_LEN + PROTO_MAX_PAYLOAD + PROTO_CRC32_LEN];
} proto_tx_t;

typedef struct {
    phy_bus_t bus;
    uint8_t expected_seq;
    bool has_synced_once;
    proto_rx_cb_t on_rx;
    void *user_ctx;
    proto_rx_stats_t stats;
    uint8_t rx_buf[PROTO_HEADER_LEN + PROTO_MAX_PAYLOAD + PROTO_CRC32_LEN];
} proto_rx_t;

uint8_t proto_crc8(const uint8_t *data, size_t len);
void proto_tx_init(proto_tx_t *tx, uint8_t data_pin, uint8_t clk_pin);

void proto_rx_init(proto_rx_t *rx, uint8_t data_pin, uint8_t clk_pin,
                   proto_rx_cb_t on_rx, void *user_ctx);
bool proto_tx_sync_session(proto_tx_t *tx);
size_t proto_tx_send_buffer(proto_tx_t *tx, const uint8_t *data, size_t len);
bool proto_rx_poll_once(proto_rx_t *rx, uint32_t hunt_timeout_us);

#ifdef __cplusplus
}
#endif
