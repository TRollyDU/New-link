#define TX_SEND_BIT(byte_var, bit_mask, clk_reg) \
    do {                                         \
        if ((byte_var) & (bit_mask)) {           \
            REG_WRITE(GPIO_OUT_W1TS_REG, data_mask); \
        } else {                                 \
            REG_WRITE(GPIO_OUT_W1TC_REG, data_mask); \
        }                                        \
        phy_delay_cycles(setup_cycles);          \
        REG_WRITE((clk_reg), clk_mask);          \
        phy_delay_cycles(hold_cycles);           \
    } while (0)

// Fixed instruction spacing for fast payloads. GPIO bus latency is additional.
#define FAST_BIT(mask, edge, spacing) do { \
    if (b & (mask)) REG_WRITE(GPIO_OUT_W1TS_REG, data_mask); \
    else REG_WRITE(GPIO_OUT_W1TC_REG, data_mask); \
    PHY_NOPS(4); \
    REG_WRITE(edge, clk_mask); \
    PHY_NOPS(spacing); \
} while (0)

#define FAST_STREAM(spacing) do { \
    for (size_t i = 0; i < len; ++i) { \
        uint8_t b = buf[i]; \
        FAST_BIT(128, GPIO_OUT_W1TS_REG, spacing); \
        FAST_BIT(64, GPIO_OUT_W1TC_REG, spacing); \
        FAST_BIT(32, GPIO_OUT_W1TS_REG, spacing); \
        FAST_BIT(16, GPIO_OUT_W1TC_REG, spacing); \
        FAST_BIT(8, GPIO_OUT_W1TS_REG, spacing); \
        FAST_BIT(4, GPIO_OUT_W1TC_REG, spacing); \
        FAST_BIT(2, GPIO_OUT_W1TS_REG, spacing); \
        FAST_BIT(1, GPIO_OUT_W1TC_REG, spacing); \
    } \
} while (0)

void IRAM_ATTR phy_tx_bytes(phy_bus_t *bus, const uint8_t *buf, size_t len,
                            const phy_timing_t *timing)
{
    const uint32_t data_mask = bus->data_mask;
    const uint32_t clk_mask = bus->clk_mask;
    const uint32_t setup_cycles = timing->setup_cycles;
    const uint32_t hold_cycles = timing->hold_cycles;


    // Ensure idle baseline: CLK=0, DATA=0
    REG_WRITE(GPIO_OUT_W1TC_REG, bus->both_mask);
    phy_delay_cycles(setup_cycles);

    if (timing->fixed_spacing && hold_cycles == PHY_FAST_HOLD_NOPS) {
        FAST_STREAM(PHY_FAST_HOLD_NOPS);
        goto finish_tx;
    }
    for (size_t i = 0; i < len; ++i) {
        uint8_t b = buf[i];
        TX_SEND_BIT(b, 0x80U, GPIO_OUT_W1TS_REG);
        TX_SEND_BIT(b, 0x40U, GPIO_OUT_W1TC_REG);
        TX_SEND_BIT(b, 0x20U, GPIO_OUT_W1TS_REG);
        TX_SEND_BIT(b, 0x10U, GPIO_OUT_W1TC_REG);
        TX_SEND_BIT(b, 0x08U, GPIO_OUT_W1TS_REG);
        TX_SEND_BIT(b, 0x04U, GPIO_OUT_W1TC_REG);
        TX_SEND_BIT(b, 0x02U, GPIO_OUT_W1TS_REG);
        TX_SEND_BIT(b, 0x01U, GPIO_OUT_W1TC_REG);
    }

finish_tx:
    // Return DATA=0 (CLK is already 0 after 8 transitions)
    REG_WRITE(GPIO_OUT_W1TC_REG, data_mask);
}

#undef TX_SEND_BIT
#undef FAST_BIT
#undef FAST_STREAM
