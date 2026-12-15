#include "adapt.h"
#include <string.h>

#define SAFE_UP_ACKS      6U
#define NORMAL_UP_ACKS   20U
#define DOWN_ERRORS       2U
#define LOSS_TIMEOUTS     5U
#define RETRY_AFTER_ACKS 64U

// Level, name, {setup, hold, fixed, guard us, bit timeout us}, bytes, ACK us.
static DRAM_ATTR const adapt_profile_t profiles[ADAPT_NUM_LEVELS] = {
    { ADAPT_SAFE,   "L0_SAFE",   { 240, 480, false, 15, 400 }, 128, 12000 },
    { ADAPT_NORMAL, "L1_NORMAL", { 4, PHY_FAST_HOLD_NOPS, true, 3, 30 }, 1024, 2500 },
    { ADAPT_TURBO,  "L2_TURBO",  { 4, PHY_FAST_HOLD_NOPS, true, 3, 25 }, 1024, 2500 },
};

static DRAM_ATTR const phy_timing_t ack_timing = { 20, 40, false, 5, 60 };

void adapt_init(adapt_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
}

const adapt_profile_t *IRAM_ATTR adapt_get_profile(uint8_t level)
{
    return &profiles[level < ADAPT_NUM_LEVELS ? level : ADAPT_SAFE];
}

const phy_timing_t *IRAM_ATTR adapt_ack_timing(uint8_t level)
{
    return level == ADAPT_SAFE ? &profiles[ADAPT_SAFE].timing : &ack_timing;
}

void adapt_on_ack(adapt_ctx_t *ctx)
{
    ctx->state = ADAPT_CONNECTED;
    ctx->consec_err = 0;
    ctx->consec_timeouts = 0;
    if (ctx->level == ADAPT_TURBO) return;

    if (ctx->cooldown) ctx->cooldown--;
    uint8_t threshold = ctx->level == ADAPT_SAFE ? SAFE_UP_ACKS : NORMAL_UP_ACKS;
    if (ctx->consec_ok < threshold) ctx->consec_ok++;
    if (ctx->consec_ok < threshold || ctx->cooldown) return;

    ctx->level++;
    ctx->level_up_count++;
    ctx->consec_ok = 0;
}

void adapt_on_error(adapt_ctx_t *ctx, bool is_timeout)
{
    ctx->consec_ok = 0;
    ctx->consec_timeouts = is_timeout ? ctx->consec_timeouts + 1U : 0;
    if (ctx->consec_timeouts >= LOSS_TIMEOUTS) {
        adapt_reset_to_link_down(ctx);
        return;
    }

    if (++ctx->consec_err < DOWN_ERRORS) return;
    ctx->consec_err = 0;
    if (ctx->level == ADAPT_SAFE) return;

    ctx->level--;
    ctx->level_down_count++;
    ctx->cooldown = RETRY_AFTER_ACKS;
}

void adapt_reset_to_link_down(adapt_ctx_t *ctx)
{
    if (ctx->state == ADAPT_CONNECTED) ctx->link_loss_count++;
    ctx->state = ADAPT_LINK_DOWN;
    ctx->level = ADAPT_SAFE;
    ctx->consec_ok = 0;
    ctx->consec_err = 0;
    ctx->consec_timeouts = 0;
    ctx->cooldown = 0;
}

const char *adapt_state_str(adapt_state_t state)
{
    return state == ADAPT_CONNECTED ? "CONNECTED" : "LINK_DOWN";
}
