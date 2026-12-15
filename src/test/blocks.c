#include "blocks.h"
#include <string.h>

static uint32_t xorshift32(uint32_t *state)
{
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static uint32_t block_seed(uint16_t id)
{
    uint32_t seed = 0xA55A1234UL ^ ((uint32_t)id * 0x9E3779B1UL);
    return seed ? seed : 0x12345678UL;
}

static uint8_t pattern_byte(uint16_t index, uint32_t *seed)
{
    static const uint8_t prefix[] = {0x00, 0xFF, 0x55, 0xA5};
    return index < sizeof(prefix) ? prefix[index] : (uint8_t)xorshift32(seed);
}

void fill_binary_block(uint8_t *buf, uint16_t total_len, uint16_t block_id)
{
    buf[0] = (uint8_t)(BENCH_BLOCK_MAGIC & 0xFFU);
    buf[1] = (uint8_t)((BENCH_BLOCK_MAGIC >> 8) & 0xFFU);
    buf[2] = (uint8_t)((BENCH_BLOCK_MAGIC >> 16) & 0xFFU);
    buf[3] = (uint8_t)((BENCH_BLOCK_MAGIC >> 24) & 0xFFU);
    buf[4] = (uint8_t)(block_id & 0xFFU);
    buf[5] = (uint8_t)((block_id >> 8) & 0xFFU);
    buf[6] = (uint8_t)(total_len & 0xFFU);
    buf[7] = (uint8_t)((total_len >> 8) & 0xFFU);

    uint32_t seed = block_seed(block_id);
    for (uint16_t i = BENCH_BLOCK_HDR_SIZE; i < total_len; i++) {
        buf[i] = pattern_byte(i - BENCH_BLOCK_HDR_SIZE, &seed);
    }
}

static bool valid_magic(const uint8_t *buf)
{
    uint32_t magic = (uint32_t)buf[0] | ((uint32_t)buf[1] << 8) |
                     ((uint32_t)buf[2] << 16) | ((uint32_t)buf[3] << 24);
    return magic == BENCH_BLOCK_MAGIC;
}

static bool verify_binary_block(const uint8_t *buf, uint16_t total_len)
{
    uint16_t block_id = (uint16_t)buf[4] | ((uint16_t)buf[5] << 8);
    uint32_t seed = block_seed(block_id);
    for (uint16_t i = BENCH_BLOCK_HDR_SIZE; i < total_len; i++) {
        if (buf[i] != pattern_byte(i - BENCH_BLOCK_HDR_SIZE, &seed)) {
            return false;
        }
    }
    return true;
}

static void commit_block(rx_verifier_t *ver, uint16_t len)
{
    if (!verify_binary_block(ver->reasm_buf, len)) {
        ver->blocks_verified_err++;
        return;
    }

    if (len == BENCH_BLOCK_SIZE) {
        uint16_t id = ver->reasm_buf[4] | ((uint16_t)ver->reasm_buf[5] << 8);
        // A missing final ACK can cause a replay after reconnect.
        if (ver->stream_started && id == ver->last_stream_id) {
            ver->stream_duplicates++;
            return;
        }
        if (ver->stream_started && id != (uint16_t)(ver->last_stream_id + 1U)) {
            ver->blocks_verified_err++;
        }
        ver->last_stream_id = id;
        ver->stream_started = true;
    }
    ver->blocks_verified_ok++;
    ver->verified_payload_bytes += len;
}

void on_rx_frame(proto_type_t type, uint8_t seq,
                        const uint8_t *payload, uint16_t len,
                        uint8_t speed_level, void *user_ctx)
{
    (void)seq;
    (void)speed_level;
    rx_verifier_t *ver = (rx_verifier_t *)user_ctx;

    if (type == PROTO_TYPE_PROBE) {
        // Session reset or reconnect probe: clear any partial pre-disconnect block
        ver->reasm_pos = 0;
        return;
    }

    // Detect standalone 4-byte "HUST" frames when not mid-reassembly
    if (ver->reasm_pos == 0 && len == 4U && memcmp(payload, "HUST", 4U) == 0) {
        ver->hust_ok_count++;
        ver->verified_payload_bytes += 4U;
        return;
    }

    // Each send_buffer call contains exactly one benchmark block.
    if (len > sizeof(ver->reasm_buf) - ver->reasm_pos) {
        ver->blocks_verified_err++;
        ver->reasm_pos = 0;
        return;
    }
    memcpy(ver->reasm_buf + ver->reasm_pos, payload, len);
    ver->reasm_pos += len;
    if (ver->reasm_pos < BENCH_BLOCK_HDR_SIZE) return;

    const uint8_t *buf = ver->reasm_buf;
    uint16_t size = buf[6] | ((uint16_t)buf[7] << 8);
    if (size > BENCH_BLOCK_SIZE || size < ver->reasm_pos || !valid_magic(buf)) {
        ver->blocks_verified_err++;
    } else if (ver->reasm_pos < size) {
        return;
    } else {
        commit_block(ver, size);
    }
    ver->reasm_pos = 0;
}
