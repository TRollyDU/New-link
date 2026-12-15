#pragma once

#include "protocol.h"

typedef enum {
    CLEAN, OPEN_LINE, CUT_BODY, DATA_LOW, CLOCK_LOW, BAD_HEADER, BAD_BIT,
    BURST, MISSING_EDGE, SKEW, JITTER, WEAK_PULSE, DROP_ACK, CORRUPT_ACK,
    RESERVED_SYMBOL
} fault_t;

void channel_init(proto_rx_t *receiver);
void inject(fault_t fault, unsigned skip_frames, unsigned attempts);
void distort(uint8_t *wire, size_t *count, bool reply, bool ternary);
