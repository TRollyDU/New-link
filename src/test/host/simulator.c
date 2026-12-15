#include "channel.h"
#include <assert.h>

static proto_rx_t *receiver;
static uint8_t samples[65536];
static size_t count, cursor;
static uint32_t output, cycles;
static bool reply, ternary, ack_sent;

void channel_init(proto_rx_t *rx)
{
    receiver = rx;
    reply = false;
    inject(CLEAN, 0, 0);
}

uint32_t phy_get_ccount(void)
{
    cycles += 20;
    return cycles;
}

uint32_t esp_rom_crc32_le(uint32_t seed, const uint8_t *data, size_t len)
{
    uint32_t crc = ~seed;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320U : 0);
        }
    }
    return ~crc;
}

void phy_init_bus(phy_bus_t *bus, uint8_t data, uint8_t clk)
{
    bus->data_pin = data;
    bus->clk_pin = clk;
    bus->data_mask = 1U << data;
    bus->clk_mask = 1U << clk;
    bus->both_mask = bus->data_mask | bus->clk_mask;
}

void phy_enter_critical(phy_bus_t *bus) { (void)bus; }
void phy_exit_critical(phy_bus_t *bus) { (void)bus; }

void phy_bus_acquire(const phy_bus_t *bus)
{
    reply = bus == &receiver->bus;
    output = 0;
    ternary = false;
    count = 1;
    samples[0] = 0;
}

void sim_write(int reg, uint32_t value)
{
    uint32_t old = output;
    if (reg == GPIO_OUT_W1TS_REG) output |= value;
    if (reg == GPIO_OUT_W1TC_REG) output &= ~value;
    if (reg == GPIO_OUT_REG) {
        output = value;
        // After the last DDR edge the sender clears DATA during the header gap.
        if (!ternary) {
            for (size_t i = count - 3; i < count; i++) samples[i] = 0;
        }
        ternary = true;
    }

    unsigned pin = reply ? PHY_RX_DATA_PIN : PHY_TX_DATA_PIN;
    // Record four samples per symbol, including both halves of each DDR clock.
    if (!ternary && !((old ^ output) & (2U << pin))) return;
    assert(count + 4 <= sizeof(samples));
    for (int i = 0; i < 4; i++) {
        samples[count++] = (output >> pin) & 3U;
    }
}

uint32_t sim_read(int reg)
{
    if (reg == GPIO_OUT_REG) return output;
    if (cursor >= count) return 0;
    unsigned pin = reply ? PHY_TX_DATA_PIN : PHY_RX_DATA_PIN;
    return (uint32_t)samples[cursor++] << pin;
}

void phy_bus_release(const phy_bus_t *bus)
{
    if (bus == &receiver->bus && !reply) return; // RX initialization
    distort(samples, &count, reply, ternary);
    cursor = 0;
    if (reply) {
        ack_sent = true;
        return;
    }

    // Replay the outgoing waveform through the real RX before TX polls its ACK.
    ack_sent = false;
    proto_rx_poll_once(receiver, 5000);
    if (!ack_sent) count = 0;
}
