#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "phy.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ADAPT_NUM_LEVELS 10

typedef enum {
    ADAPT_LINK_DOWN = 0,   // No physical link detected; probing at Level 0
    ADAPT_TRAINING  = 1,   // Fast ramp-up after link establishment
    ADAPT_CONNECTED = 2,
} adapt_state_t;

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
    uint32_t consec_ok;
    uint32_t consec_err;
    uint32_t consec_timeouts;
    bool just_stepped_up;
    uint32_t frames_at_level;
    uint32_t cooldown[ADAPT_NUM_LEVELS];
    uint32_t backoff[ADAPT_NUM_LEVELS];

    // Telemetry counters
    uint32_t level_up_count;
    uint32_t level_down_count;
    uint32_t link_loss_count;
} adapt_ctx_t;

void adapt_init(adapt_ctx_t *ctx);
const adapt_profile_t *adapt_get_profile(uint8_t level);

static inline const adapt_profile_t *adapt_current_profile(const adapt_ctx_t *ctx)
{
    return adapt_get_profile(ctx->level);
}

uint8_t adapt_get_ack_level(uint8_t tx_level);
void adapt_on_ack(adapt_ctx_t *ctx);
void adapt_on_error(adapt_ctx_t *ctx, bool is_timeout);
void adapt_reset_to_link_down(adapt_ctx_t *ctx);
const char *adapt_state_str(adapt_state_t state);

#ifdef __cplusplus
}
#endif
