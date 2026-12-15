#pragma once

#include "phy.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { ADAPT_SAFE, ADAPT_NORMAL, ADAPT_TURBO, ADAPT_NUM_LEVELS };

typedef enum { ADAPT_LINK_DOWN, ADAPT_CONNECTED } adapt_state_t;

typedef struct {
    uint8_t level;
    const char *name;
    phy_timing_t timing;
    uint16_t max_payload;
    uint32_t ack_timeout_us;
} adapt_profile_t;

typedef struct {
    uint8_t level;
    adapt_state_t state;
    uint8_t consec_ok, consec_err, consec_timeouts;
    uint8_t cooldown;

    // Telemetry counters
    uint32_t level_up_count, level_down_count, link_loss_count;
} adapt_ctx_t;

// Zero-initialize a new context to start disconnected at SAFE.
const adapt_profile_t *adapt_get_profile(uint8_t level);

const phy_timing_t *adapt_ack_timing(uint8_t level);
void adapt_on_ack(adapt_ctx_t *ctx);
void adapt_on_error(adapt_ctx_t *ctx, bool is_timeout);
void adapt_reset_to_link_down(adapt_ctx_t *ctx);

#ifdef __cplusplus
}
#endif
