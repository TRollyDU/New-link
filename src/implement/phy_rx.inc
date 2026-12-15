bool IRAM_ATTR phy_rx_hunt_sync(const phy_bus_t *bus, uint16_t sync_word,
                                uint32_t timeout_us, uint32_t *phase)
{
    const uint32_t start = phy_get_ccount();
    uint32_t previous = REG_READ(GPIO_IN_REG) & bus->clk_mask;
    uint16_t shift = 0;

    do {
        uint32_t sample = REG_READ(GPIO_IN_REG);
        uint32_t clock = sample & bus->clk_mask;
        if (clock == previous) continue;

        previous = clock;
        shift = (shift << 1) | ((sample >> bus->data_pin) & 1U);
        if (shift == sync_word) {
            *phase = clock;
            return true;
        }
    } while ((uint32_t)(phy_get_ccount() - start) < PHY_US_TO_CYCLES(timeout_us));
    return false;
}

// Read DATA from the same sample as the edge. Eight edges restore the phase.
static inline __attribute__((always_inline)) bool read_ddr(
    uint8_t *buf, size_t len, unsigned data_pin, uint32_t clock_mask,
    uint32_t phase, uint32_t timeout_spins)
{
    const uint32_t opposite = phase ^ clock_mask;

    for (size_t i = 0; i < len; i++) {
        uint32_t value = 0;
        #pragma GCC unroll 8
        for (int bit = 7; bit >= 0; bit--) {
            uint32_t expected = (bit & 1) ? opposite : phase;
            uint32_t sample, budget = timeout_spins;
            do {
                sample = REG_READ(GPIO_IN_REG);
                if ((sample & clock_mask) == expected) break;
                if (!--budget) return false;
            } while (true);
            value |= ((sample >> data_pin) & 1U) << bit;
        }
        buf[i] = (uint8_t)value;
    }
    return true;
}

bool IRAM_ATTR phy_rx_bytes(const phy_bus_t *bus, uint8_t *buf, size_t len,
                            uint32_t phase, uint32_t timeout_us)
{
    // Constant pins let the ESP32 sample fast DDR with bit-test instructions.
    uint32_t spins = timeout_us * 16U;
    if (!phase && bus->data_pin == PHY_RX_DATA_PIN && bus->clk_mask == (1U << PHY_RX_CLK_PIN))
        return read_ddr(buf, len, PHY_RX_DATA_PIN, 1U << PHY_RX_CLK_PIN, 0, spins);
    return read_ddr(buf, len, bus->data_pin, bus->clk_mask, phase, spins);
}

void IRAM_ATTR phy_wait_line_idle(const phy_bus_t *bus, uint32_t idle_us, uint32_t max_wait_us)
{
    // Ternary payloads may toggle only DATA for long runs.
    const uint32_t total_start = phy_get_ccount();
    uint32_t idle_start = total_start;
    uint32_t previous = REG_READ(GPIO_IN_REG) & bus->both_mask;

    while ((uint32_t)(phy_get_ccount() - total_start) < PHY_US_TO_CYCLES(max_wait_us)) {
        uint32_t current = REG_READ(GPIO_IN_REG) & bus->both_mask;
        if (current != previous) {
            previous = current;
            idle_start = phy_get_ccount();
        } else if ((uint32_t)(phy_get_ccount() - idle_start) >= PHY_US_TO_CYCLES(idle_us))
            return;
    }
}
