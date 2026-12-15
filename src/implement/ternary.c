#include "ternary.h"

_Static_assert(PHY_TX_CLK_PIN == PHY_TX_DATA_PIN + 1, "TX pair must be adjacent");
_Static_assert(PHY_RX_CLK_PIN == PHY_RX_DATA_PIN + 1, "RX pair must be adjacent");

// Each pair of nonzero XOR masks encodes 3 bits. Reserve (3,3).
// Group four transitions to amortize table lookups over six payload bits.
static uint32_t changes[64][4];
static uint8_t decode[256];

void ternary_init(void)
{
    for (unsigned i = 0; i < 256; i++) decode[i] = 0xff;
    for (unsigned i = 0; i < 64; i++) {
        unsigned code = 0;
        for (unsigned j = 0; j < 4; j++) {
            unsigned triple = (i >> (j < 2 ? 3 : 0)) & 7;
            unsigned mask = 1 + (j & 1 ? triple % 3 : triple / 3);
            changes[i][j] = mask << PHY_TX_DATA_PIN;
            code = (code << 2) | mask;
        }
        decode[code] = i;
    }
}

// TX has exclusive ownership of GPIO_OUT during the burst in this firmware.
// Preserve idle outputs and change both pins in a single APB transaction.
#define SEND_SYMBOL(index) do { \
    state ^= masks[index]; \
    REG_WRITE(GPIO_OUT_REG, state); \
    PHY_NOPS(47); \
} while (0)

void IRAM_ATTR ternary_send(const uint8_t *data, size_t len)
{
    uint32_t state = REG_READ(GPIO_OUT_REG) & ~(3U << PHY_TX_DATA_PIN);
    // Zero-pad the final word on the wire only. LEN and CRC cover real bytes.
    for (size_t i = 0; i < len; i += 3) {
        uint32_t word = (uint32_t)data[i] << 16;
        if (i + 1 < len) word |= (uint32_t)data[i + 1] << 8;
        if (i + 2 < len) word |= data[i + 2];
        for (int shift = 18; shift >= 0; shift -= 6) {
            const uint32_t *masks = changes[(word >> shift) & 63U];
            SEND_SYMBOL(0);
            SEND_SYMBOL(1);
            SEND_SYMBOL(2);
            SEND_SYMBOL(3);
        }
    }
}

// Resample after detecting a change to tolerate skew on dual transitions.
#define READ_SYMBOL() do { \
    unsigned remaining = 400; \
    while (((REG_READ(GPIO_IN_REG) >> PHY_RX_DATA_PIN) & 3U) == last) { \
        if (!--remaining) return false; \
    } \
    last = (REG_READ(GPIO_IN_REG) >> PHY_RX_DATA_PIN) & 3U; \
    symbols = (symbols << 2) | last; \
} while (0)

bool IRAM_ATTR ternary_receive(uint8_t *data, size_t len)
{
    unsigned last = 0;
    for (size_t i = 0; i < len; i += 3) {
        uint32_t word = 0;
        for (int group = 0; group < 4; group++) {
            unsigned symbols = last;
            READ_SYMBOL();
            READ_SYMBOL();
            READ_SYMBOL();
            READ_SYMBOL();
            unsigned value = decode[(symbols ^ (symbols >> 2)) & 255U];
            if (value > 63U) return false;
            word = (word << 6) | value;
        }
        data[i] = word >> 16;
        if (i + 1 < len) data[i + 1] = word >> 8;
        if (i + 2 < len) data[i + 2] = word;
    }
    return true;
}
