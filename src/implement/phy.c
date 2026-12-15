#include "phy.h"

#ifndef LINK_HOST_TEST
#include "driver/gpio.h"

void phy_init_bus(phy_bus_t *bus, uint8_t data_pin, uint8_t clk_pin)
{
    bus->data_pin = data_pin;
    bus->clk_pin = clk_pin;
    bus->data_mask = (1UL << data_pin);
    bus->clk_mask = (1UL << clk_pin);
    bus->both_mask = bus->data_mask | bus->clk_mask;
    portMUX_INITIALIZE(&bus->spinlock);

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << data_pin) | (1ULL << clk_pin),
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);

    gpio_set_drive_capability((gpio_num_t)data_pin, GPIO_DRIVE_CAP_1);
    gpio_set_drive_capability((gpio_num_t)clk_pin, GPIO_DRIVE_CAP_1);

    // Pre-clear output latches to LOW before ever enabling output driver.
    REG_WRITE(GPIO_OUT_W1TC_REG, bus->both_mask);
    REG_WRITE(GPIO_ENABLE_W1TC_REG, bus->both_mask);
}

void IRAM_ATTR phy_bus_acquire(const phy_bus_t *bus)
{
    REG_WRITE(GPIO_OUT_W1TC_REG, bus->both_mask);
    REG_WRITE(GPIO_ENABLE_W1TS_REG, bus->both_mask);
}

void IRAM_ATTR phy_bus_release(const phy_bus_t *bus)
{
    REG_WRITE(GPIO_OUT_W1TC_REG, bus->both_mask);
    REG_WRITE(GPIO_ENABLE_W1TC_REG, bus->both_mask);
}

void IRAM_ATTR phy_enter_critical(phy_bus_t *bus)
{
    portENTER_CRITICAL(&bus->spinlock);
}

void IRAM_ATTR phy_exit_critical(phy_bus_t *bus)
{
    portEXIT_CRITICAL(&bus->spinlock);
}
#endif

// Keep the timing-sensitive GPIO loops in the same translation unit.
#include "phy_tx.inc"
#include "phy_rx.inc"

uint8_t phy_read_raw_pins(const phy_bus_t *bus)
{
    uint32_t reg = REG_READ(GPIO_IN_REG);
    uint8_t data_bit = (uint8_t)((reg >> bus->data_pin) & 1U);
    uint8_t clk_bit = (uint8_t)((reg >> bus->clk_pin) & 1U);
    return (uint8_t)(data_bit | (clk_bit << 1));
}

void phy_set_raw_pins(const phy_bus_t *bus, bool data_high, bool clk_high)
{
    if (data_high) {
        REG_WRITE(GPIO_OUT_W1TS_REG, bus->data_mask);
    } else {
        REG_WRITE(GPIO_OUT_W1TC_REG, bus->data_mask);
    }
    if (clk_high) {
        REG_WRITE(GPIO_OUT_W1TS_REG, bus->clk_mask);
    } else {
        REG_WRITE(GPIO_OUT_W1TC_REG, bus->clk_mask);
    }
}
