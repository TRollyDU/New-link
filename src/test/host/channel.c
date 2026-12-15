#include "channel.h"
#include <assert.h>
#include <string.h>

static fault_t fault;
static unsigned skip, remaining;

void inject(fault_t mode, unsigned skip_frames, unsigned attempts)
{
    fault = mode;
    skip = skip_frames;
    remaining = attempts;
}

// Each symbol lasts four samples. Alternate short and long clock periods.
static void jitter(uint8_t *wire, size_t start, size_t count)
{
    for (size_t i = start; i + 8 <= count; i += 8) {
        wire[i + 3] = wire[i + 4];
    }
}

void distort(uint8_t *wire, size_t *count, bool reply, bool ternary)
{
    bool target_ack = fault == DROP_ACK || fault == CORRUPT_ACK;
    if (!remaining || reply != target_ack) return;
    if (skip) {
        skip--;
        return;
    }
    remaining--;

    size_t header = 1 + 16 * 4;
    size_t body = header + PROTO_HEADER_LEN * 8 * 4;
    size_t point = body + 8 * 4;
    if (!reply) assert(point + 16 < *count);

    switch (fault) {
    case RESERVED_SYMBOL:
        assert(ternary);
        // Both wires toggle twice. The pair (3,3) is not in the codebook.
        memset(wire + body, 3, 4);
        memset(wire + body + 4, 0, 4);
        break;
    case DROP_ACK:
    case OPEN_LINE:
        *count = 0;
        break;
    case CUT_BODY:
        *count = point;
        break;
    case DATA_LOW:
    case CLOCK_LOW:
        for (size_t i = point; i < *count; i++) {
            wire[i] &= fault == DATA_LOW ? 2 : 1;
        }
        break;
    case BAD_HEADER:
    case CORRUPT_ACK:
        wire[header] ^= 1;
        break;
    case BAD_BIT:
    case BURST:
        for (unsigned i = 0; i < (fault == BAD_BIT ? 4U : 16U); i++) wire[point + i] ^= 1;
        break;
    case WEAK_PULSE:
        // One entire pulse stays below the input threshold.
        memset(wire + point, wire[point - 1], 4);
        break;
    case MISSING_EDGE:
        assert(!ternary);
        for (size_t i = point; i < point + 4; i++) wire[i] ^= 2;
        break;
    case SKEW:
        // DATA lags the second line by a quarter symbol.
        for (size_t i = body; i < *count; i += 4) {
            wire[i] = (wire[i] & 2) | (wire[i - 1] & 1);
        }
        break;
    case JITTER:
        jitter(wire, body, *count);
        break;
    case CLEAN:
        break;
    }
}
