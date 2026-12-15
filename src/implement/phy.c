#include "phy.h"

#ifndef LINK_HOST_TEST
#include "driver/gpio.h"

void phy_init_bus(phy_bus_t *bus, uint8_t data_pin, uint8_t clk_pin)
{
    bus->data_pin = data_pin;
    bus->data_mask = (1UL << data_pin);
    bus->clk_mask = (1UL << clk_pin);
    bus->both_mask = bus->data_mask | bus->clk_mask;
    portMUX_INITIALIZE(&bus->spinlock);

    gpio_config_t io_conf = {
        .pin_bit_mask = bus->both_mask,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);

    gpio_set_drive_capability((gpio_num_t)data_pin, GPIO_DRIVE_CAP_1);
    gpio_set_drive_capability((gpio_num_t)clk_pin, GPIO_DRIVE_CAP_1);

    phy_bus_release(bus);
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
#endif

#include "phy_tx.inc"
#include "phy_rx.inc"
