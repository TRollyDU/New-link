#include "adapt.h"
#include <assert.h>
#include <stdio.h>

static void acknowledge(adapt_ctx_t *ctx, unsigned count)
{
    while (count--) adapt_on_ack(ctx);
}

void test_adaptation(void)
{
    adapt_ctx_t ctx;
    adapt_init(&ctx);
    assert(ctx.level == ADAPT_SAFE && ctx.state == ADAPT_LINK_DOWN);
    acknowledge(&ctx, 5);
    assert(ctx.level == ADAPT_SAFE && ctx.state == ADAPT_CONNECTED);
    adapt_on_ack(&ctx);
    assert(ctx.level == ADAPT_NORMAL);
    acknowledge(&ctx, 19);
    adapt_on_error(&ctx, false);
    acknowledge(&ctx, 19);
    assert(ctx.level == ADAPT_NORMAL);
    adapt_on_ack(&ctx);
    assert(ctx.level == ADAPT_TURBO && ctx.level_up_count == 2);
    puts("PASS SAFE and NORMAL require 6 and 20 consecutive ACKs");

    adapt_on_error(&ctx, true);
    assert(ctx.level == ADAPT_TURBO);
    adapt_on_error(&ctx, false);
    assert(ctx.level == ADAPT_NORMAL && ctx.consec_timeouts == 0);
    acknowledge(&ctx, 63);
    assert(ctx.level == ADAPT_NORMAL);
    adapt_on_ack(&ctx);
    assert(ctx.level == ADAPT_TURBO);
    puts("PASS two errors trigger fallback and 64 ACKs allow retry");

    for (unsigned i = 0; i < 4; i++) adapt_on_error(&ctx, true);
    assert(ctx.level == ADAPT_SAFE && ctx.state == ADAPT_CONNECTED);
    adapt_on_error(&ctx, true);
    assert(ctx.state == ADAPT_LINK_DOWN && ctx.link_loss_count == 1);
    assert(ctx.level_down_count == 3 && ctx.cooldown == 0);
    acknowledge(&ctx, 6);
    assert(ctx.level == ADAPT_NORMAL && ctx.state == ADAPT_CONNECTED);
    puts("PASS five timeouts across levels reset link and clear cooldown");
}
