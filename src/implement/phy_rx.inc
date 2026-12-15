bool IRAM_ATTR phy_rx_hunt_sync(const phy_bus_t *bus, uint16_t sync_word,
                                uint32_t timeout_us, uint32_t *out_clk_state)
{
    const uint32_t clk_mask = bus->clk_mask;
    const uint8_t data_pin = bus->data_pin;
    const uint32_t timeout_cycles = PHY_US_TO_CYCLES(timeout_us);
    const uint32_t start_cc = phy_get_ccount();

    uint32_t prev_clk = REG_READ(GPIO_IN_REG) & clk_mask;
    uint16_t shift = 0;

    while (true) {
        uint32_t reg = REG_READ(GPIO_IN_REG);
        uint32_t cur_clk = reg & clk_mask;

        if (cur_clk != prev_clk) {
            prev_clk = cur_clk;
            uint32_t bit = (reg >> data_pin) & 1U;
            shift = (uint16_t)((shift << 1) | bit);
            if (shift == sync_word) {
                *out_clk_state = cur_clk;
                return true;
            }
        }

        if ((uint32_t)(phy_get_ccount() - start_cc) >= timeout_cycles) {
            return false;
        }
    }
}

#define RX_READ_BIT(out_byte) \
    do { \
        uint32_t spins = bit_timeout_spins; \
        uint32_t reg; \
        while (true) { \
            reg = REG_READ(GPIO_IN_REG); \
            uint32_t cur_clk = reg & clk_mask; \
            if (cur_clk != prev_clk) { \
                prev_clk = cur_clk; \
                break; \
            } \
            if (--spins == 0U) { \
                ok = false; \
                goto done; \
            } \
        } \
        (out_byte) = (uint8_t)(((out_byte) << 1) | ((reg >> data_pin) & 1U)); \
    } while (0)

#define RX_EDGE(high, shift) do { \
    uint32_t budget = bit_timeout_spins; \
    uint32_t sample; \
    do { \
        sample = REG_READ(GPIO_IN_REG); \
        if (((sample >> PHY_RX_CLK_PIN) & 1U) == (high)) break; \
        if (--budget == 0) { ok = false; goto done; } \
    } while (true); \
    value |= ((sample >> PHY_RX_DATA_PIN) & 1U) << (shift); \
} while (0)

bool IRAM_ATTR phy_rx_bytes(phy_bus_t *bus, uint8_t *buf, size_t len,
                            uint32_t *io_clk_state, const phy_timing_t *timing,
                            bool critical_section)
{
    const uint32_t clk_mask = bus->clk_mask;
    const uint8_t data_pin = bus->data_pin;
    // ~15-20 CPU cycles per poll iteration -> >= 12 spins/us safely bounds wait without CCOUNT read
    const uint32_t bit_timeout_spins = timing->bit_timeout_us * 16U;

    uint32_t prev_clk = *io_clk_state;
    bool ok = true;

    if (critical_section) {
        portENTER_CRITICAL(&bus->spinlock);
    }

    if (prev_clk == 0 && data_pin == PHY_RX_DATA_PIN && bus->clk_pin == PHY_RX_CLK_PIN) {
        for (size_t i = 0; i < len; i++) {
            uint32_t value = 0;
            RX_EDGE(1, 7);
            RX_EDGE(0, 6);
            RX_EDGE(1, 5);
            RX_EDGE(0, 4);
            RX_EDGE(1, 3);
            RX_EDGE(0, 2);
            RX_EDGE(1, 1);
            RX_EDGE(0, 0);
            buf[i] = (uint8_t)value;
        }
        goto done;
    }
    for (size_t i = 0; i < len; ++i) {
        uint8_t byte_val = 0;
        RX_READ_BIT(byte_val);
        RX_READ_BIT(byte_val);
        RX_READ_BIT(byte_val);
        RX_READ_BIT(byte_val);
        RX_READ_BIT(byte_val);
        RX_READ_BIT(byte_val);
        RX_READ_BIT(byte_val);
        RX_READ_BIT(byte_val);
        buf[i] = byte_val;
    }

done:
    if (critical_section) {
        portEXIT_CRITICAL(&bus->spinlock);
    }
    *io_clk_state = prev_clk;
    return ok;
}

#undef RX_READ_BIT
#undef RX_EDGE

void IRAM_ATTR phy_wait_line_idle(const phy_bus_t *bus, uint32_t idle_us, uint32_t max_wait_us)
{
    // Ternary payloads may toggle only DATA for long runs.
    const uint32_t line_mask = bus->both_mask;
    const uint32_t idle_cycles = PHY_US_TO_CYCLES(idle_us);
    const uint32_t max_cycles = PHY_US_TO_CYCLES(max_wait_us);

    const uint32_t total_start = phy_get_ccount();
    uint32_t idle_start = total_start;
    uint32_t previous = REG_READ(GPIO_IN_REG) & line_mask;

    while ((uint32_t)(phy_get_ccount() - total_start) < max_cycles) {
        uint32_t current = REG_READ(GPIO_IN_REG) & line_mask;
        if (current != previous) {
            previous = current;
            idle_start = phy_get_ccount();
        } else if ((uint32_t)(phy_get_ccount() - idle_start) >= idle_cycles) {
            break;
        }
    }
}
