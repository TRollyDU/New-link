#pragma once

#include "protocol.h"

#define BENCH_BLOCK_MAGIC      0x42544C31UL // "BTL1"
#define BENCH_BLOCK_HDR_SIZE   8U           // magic(4) + block_id(2) + total_len(2)
#define BENCH_BLOCK_SIZE       4096U        // 4 KB per verified binary block

typedef struct {
    uint32_t hust_ok_count;
    uint32_t blocks_verified_ok;
    uint32_t blocks_verified_err;
    uint32_t stream_duplicates;
    uint16_t last_stream_id;
    bool stream_started;
    uint64_t verified_payload_bytes;
    uint8_t  reasm_buf[BENCH_BLOCK_SIZE];
    size_t   reasm_pos;
} rx_verifier_t;

void fill_binary_block(uint8_t *buf, uint16_t total_len, uint16_t block_id);
void on_rx_frame(proto_type_t type, uint8_t seq, const uint8_t *payload,
                 uint16_t len, uint8_t speed_level, void *user_ctx);
