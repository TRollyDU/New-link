#include "adapt.h"
#include <string.h>

#define ADAPT_TRAINING_UP_THRESH   6U
#define ADAPT_STEADY_UP_THRESH     20U
#define ADAPT_DOWN_ERR_THRESH      2U
#define ADAPT_LINK_LOSS_TIMEOUTS   5U
#define ADAPT_BASE_COOLDOWN        64U
#define ADAPT_MAX_COOLDOWN         320U
#define ADAPT_SAFE_ACK_MAX_LEVEL   5U

// Level, name, {setup, hold, fixed, guard us, bit timeout us}, bytes, ACK us.
static DRAM_ATTR const adapt_profile_t s_profiles[ADAPT_NUM_LEVELS] = {
    { 0, "L0_SAFE", { 240, 480, false, 15, 400 }, 128, 12000 },
    { 1, "L1_VLONG", { 120, 240, false, 12, 250 }, 256, 10000 },
    { 2, "L2_LONG", { 72, 144, false, 10, 180 }, 256, 8000 },
    { 3, "L3_MED_L", { 48, 96, false, 8, 120 }, 512, 6000 },
    { 4, "L4_MED", { 32, 64, false, 6, 80 }, 512, 5000 },
    { 5, "L5_FAST", { 20, 40, false, 5, 60 }, 1024, 4000 },
    { 6, "L6_HIGH", { 12, 26, false, 4, 45 }, 1024, 3000 },
    { 7, "L7_TURBO", { 8, 18, false, 4, 35 }, 1024, 3000 },
    { 8, "L8_HYPER", { 4, PHY_FAST_HOLD_NOPS, true, 3, 30 }, 1024, 2500 },
    { 9, "L9_TERNARY", { 4, PHY_FAST_HOLD_NOPS, true, 3, 25 }, 1024, 2500 },
};

void adapt_init(adapt_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    adapt_reset_to_link_down(ctx);
}

const adapt_profile_t * IRAM_ATTR adapt_get_profile(uint8_t level)
{
    if (level >= ADAPT_NUM_LEVELS) {
        level = ADAPT_NUM_LEVELS - 1;
    }
    return &s_profiles[level];
}

uint8_t IRAM_ATTR adapt_get_ack_level(uint8_t tx_level)
{
    if (tx_level > ADAPT_SAFE_ACK_MAX_LEVEL) {
        return ADAPT_SAFE_ACK_MAX_LEVEL;
    }
    return tx_level;
}

void adapt_on_ack(adapt_ctx_t *ctx)
{
    ctx->consec_ok++;
    ctx->consec_err = 0;
    ctx->consec_timeouts = 0;
    ctx->frames_at_level++;

    if (ctx->state == ADAPT_LINK_DOWN) {
        ctx->state = ADAPT_TRAINING;
    }

    if (ctx->just_stepped_up && ctx->frames_at_level >= 10U) {
        ctx->just_stepped_up = false;
        ctx->backoff[ctx->level] = ADAPT_BASE_COOLDOWN;
    }

    // Decrement cooldown counters for higher levels
    for (int i = 0; i < ADAPT_NUM_LEVELS; ++i) {
        if (ctx->cooldown[i] > 0) {
            ctx->cooldown[i]--;
        }
    }

    if (ctx->level >= ADAPT_NUM_LEVELS - 1) {
        if (ctx->state == ADAPT_TRAINING && ctx->frames_at_level >= 10U) {
            ctx->state = ADAPT_CONNECTED;
        }
        return;
    }

    uint8_t next_level = (uint8_t)(ctx->level + 1U);
    uint32_t thresh = (ctx->state == ADAPT_TRAINING) ? ADAPT_TRAINING_UP_THRESH : ADAPT_STEADY_UP_THRESH;

    if (ctx->consec_ok >= thresh && ctx->cooldown[next_level] == 0) {
        ctx->level = next_level;
        ctx->consec_ok = 0;
        ctx->frames_at_level = 0;
        ctx->just_stepped_up = true;
        ctx->level_up_count++;
    }
}

void adapt_on_error(adapt_ctx_t *ctx, bool is_timeout)
{
    ctx->consec_err++;
    ctx->consec_ok = ctx->consec_err == 1U ? ctx->consec_ok / 2U : 0;
    ctx->consec_timeouts = is_timeout ? ctx->consec_timeouts + 1U : 0;

    // Physical wire disconnect or complete signal loss
    if (ctx->consec_timeouts >= ADAPT_LINK_LOSS_TIMEOUTS) {
        adapt_reset_to_link_down(ctx);
        return;
    }

    bool probe_failed = ctx->just_stepped_up && ctx->frames_at_level < 4U;
    if (!probe_failed && ctx->consec_err < ADAPT_DOWN_ERR_THRESH) return;

    if (ctx->level > 0) {
        uint8_t level = ctx->level--;
        ctx->level_down_count++;
        if (probe_failed) {
            uint32_t delay = ctx->backoff[level];
            ctx->cooldown[level] = delay;
            ctx->backoff[level] = delay * 2U < ADAPT_MAX_COOLDOWN ? delay * 2U : ADAPT_MAX_COOLDOWN;
            ctx->state = ADAPT_CONNECTED;
        }
    }
    ctx->consec_err = 0;
    ctx->frames_at_level = 0;
    ctx->just_stepped_up = false;
}

void adapt_reset_to_link_down(adapt_ctx_t *ctx)
{
    if (ctx->state != ADAPT_LINK_DOWN) {
        ctx->link_loss_count++;
    }
    ctx->level = 0;
    ctx->state = ADAPT_LINK_DOWN;
    ctx->consec_ok = 0;
    ctx->consec_err = 0;
    ctx->consec_timeouts = 0;
    ctx->frames_at_level = 0;
    ctx->just_stepped_up = false;
    for (int i = 0; i < ADAPT_NUM_LEVELS; ++i) {
        ctx->cooldown[i] = 0;
        ctx->backoff[i] = ADAPT_BASE_COOLDOWN;
    }
}

const char *adapt_state_str(adapt_state_t state)
{
    switch (state) {
        case ADAPT_LINK_DOWN: return "LINK_DOWN";
        case ADAPT_TRAINING:  return "TRAINING";
        case ADAPT_CONNECTED: return "CONNECTED";
        default:              return "UNKNOWN";
    }
}
