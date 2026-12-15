// Each byte starts and ends with CLK low. Send the most significant bit first.
void IRAM_ATTR phy_tx_bytes(phy_bus_t *bus, const uint8_t *buf, size_t len,
                            const phy_timing_t *timing)
{
    const uint32_t data = bus->data_mask;
    const uint32_t clock = bus->clk_mask;
    REG_WRITE(GPIO_OUT_W1TC_REG, bus->both_mask);
    phy_delay_cycles(timing->setup_cycles);

    for (size_t i = 0; i < len; i++) {
        uint8_t byte = buf[i];
        #pragma GCC unroll 8
        for (int bit = 7; bit >= 0; bit--) {
            if (byte & (1U << bit)) REG_WRITE(GPIO_OUT_W1TS_REG, data);
            else REG_WRITE(GPIO_OUT_W1TC_REG, data);

            if (timing->fixed_spacing) PHY_NOPS(4);
            else phy_delay_cycles(timing->setup_cycles);

            if (bit & 1) REG_WRITE(GPIO_OUT_W1TS_REG, clock);
            else REG_WRITE(GPIO_OUT_W1TC_REG, clock);

            if (timing->fixed_spacing) PHY_NOPS(PHY_FAST_HOLD_NOPS);
            else phy_delay_cycles(timing->hold_cycles);
        }
    }
    REG_WRITE(GPIO_OUT_W1TC_REG, data);
}
