#include "blocks.h"
#include "channel.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

void test_adaptation(void);

static proto_tx_t tx;
static proto_rx_t rx;
static rx_verifier_t verified;
static uint8_t block[BENCH_BLOCK_SIZE];

static void start(unsigned level)
{
    memset(&verified, 0, sizeof(verified));
    channel_init(&rx);
    proto_tx_init(&tx, PHY_TX_DATA_PIN, PHY_TX_CLK_PIN);
    proto_rx_init(&rx, PHY_RX_DATA_PIN, PHY_RX_CLK_PIN, on_rx_frame, &verified);
    assert(proto_tx_sync_session(&tx));
    tx.adapt.level = level;
    tx.adapt.state = ADAPT_CONNECTED;
    fill_binary_block(block, sizeof(block), 42);
}

static void send_block(void)
{
    assert(proto_tx_send_buffer(&tx, block, sizeof(block)) == sizeof(block));
    assert(!verified.blocks_verified_err && !verified.reasm_pos);
    assert(verified.verified_payload_bytes == verified.blocks_verified_ok * sizeof(block));
    assert(memcmp(block, verified.reasm_buf, sizeof(block)) == 0);
}

static void transient(unsigned level, fault_t fault, bool expect_retry)
{
    start(level);
    inject(fault, 0, 1);
    send_block();
    assert(verified.blocks_verified_ok == 1);
    assert((tx.stats.retransmissions > 0) == expect_retry);
    if (fault == BAD_HEADER) assert(rx.stats.hdr_crc_errors == 1);
    if (fault == RESERVED_SYMBOL) assert(rx.stats.payload_timeouts == 1);
    if (fault == BAD_BIT && level == ADAPT_NORMAL) assert(rx.stats.payload_crc_errors == 1);
    if (fault == DROP_ACK || fault == CORRUPT_ACK) assert(rx.stats.dup_frames == 1);
    printf("PASS level=%u fault=%d retries=%llu\n", level, fault,
           (unsigned long long)tx.stats.retransmissions);
}

static void outage(fault_t fault)
{
    start(ADAPT_TURBO);
    // Interrupt frame two or lose all ACKs after committing the last frame.
    bool committed = fault == DROP_ACK;
    inject(fault, committed ? 3 : 1, 5);
    size_t sent = proto_tx_send_buffer(&tx, block, sizeof(block));
    assert(sent == (committed ? 3072U : 1024U));
    assert(tx.adapt.state == ADAPT_LINK_DOWN && tx.adapt.level == 0);
    assert(verified.blocks_verified_ok == (unsigned)committed);

    inject(OPEN_LINE, 0, 6);
    assert(!proto_tx_sync_session(&tx));
    assert(proto_tx_sync_session(&tx));
    assert(verified.reasm_pos == 0);
    send_block();
    assert(verified.blocks_verified_ok == 1);
    assert(verified.stream_duplicates == (unsigned)committed);
    for (unsigned id = 43; id <= 64; id++) {
        fill_binary_block(block, sizeof(block), id);
        send_block();
    }
    assert(tx.adapt.level == ADAPT_TURBO);
    assert(verified.blocks_verified_ok == 23);
    puts("PASS disconnect, failed probes, reconnect, replay, retrain L2");
}

static void rollover(void)
{
    start(ADAPT_TURBO);
    tx.next_seq = rx.expected_seq = 254;
    fill_binary_block(block, sizeof(block), UINT16_MAX);
    inject(DROP_ACK, 1, 1);
    send_block();
    assert(tx.next_seq == 2 && rx.expected_seq == 2);
    fill_binary_block(block, sizeof(block), 0);
    send_block();
    assert(verified.blocks_verified_ok == 2);
    puts("PASS sequence and block ID wrap");
}

static void intermittent(void)
{
    start(ADAPT_TURBO);
    const fault_t faults[] = {BAD_HEADER, DROP_ACK, BAD_BIT, BURST, CUT_BODY, WEAK_PULSE};
    for (unsigned i = 0; i < 128; i++) {
        fill_binary_block(block, sizeof(block), i);
        inject(faults[i % 6], i % 4, i % 8 == 0 ? 2 : 1);
        send_block();
        assert(verified.blocks_verified_ok == i + 1);
    }
    assert(tx.adapt.level_down_count && tx.adapt.level_up_count);
    assert(tx.adapt.link_loss_count == 0);
    puts("PASS intermittent faults across 128 blocks with fallback and retraining");
}

static void boundaries(void)
{
    start(ADAPT_TURBO);
    // Reference bytes for block 42, independent of the shared pattern generator.
    static const uint8_t reference[] = {
        0x00, 0xff, 0x55, 0xa5, 0xcc, 0x71, 0xa1, 0xfe, 0x13, 0x08, 0x6f, 0x9c
    };
    assert(!memcmp(block + BENCH_BLOCK_HDR_SIZE, reference, sizeof(reference)));
    const uint16_t sizes[] = {9, 10, 11, 63, 255, 513, 1023, 1024, 1025, 2048, 4095};
    for (unsigned i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        size_t n = sizes[i];
        fill_binary_block(block, n, i);
        assert(proto_tx_send_buffer(&tx, block, n) == n);
        assert(verified.blocks_verified_ok == i + 1 && !verified.blocks_verified_err);
        assert(!memcmp(verified.reasm_buf, block, n));
    }
    puts("PASS L2 padding and fragment boundaries");
}

int main(void)
{
    assert(esp_rom_crc32_le(0, (const uint8_t *)"123456789", 9) == 0xcbf43926);
    test_adaptation();
    boundaries();
    for (unsigned level = ADAPT_NORMAL; level <= ADAPT_TURBO; level++) {
        transient(level, CLEAN, false);
        transient(level, JITTER, false);
        transient(level, SKEW, level == ADAPT_NORMAL);
        transient(level, WEAK_PULSE, true);
        transient(level, DATA_LOW, true);
        transient(level, CLOCK_LOW, true);
        transient(level, BAD_HEADER, true);
        transient(level, BAD_BIT, true);
        transient(level, BURST, true);
        transient(level, DROP_ACK, true);
        transient(level, CORRUPT_ACK, true);
    }
    transient(ADAPT_NORMAL, MISSING_EDGE, true);
    transient(ADAPT_TURBO, RESERVED_SYMBOL, true);
    outage(CUT_BODY);
    outage(DROP_ACK);
    rollover();
    intermittent();
    return 0;
}
