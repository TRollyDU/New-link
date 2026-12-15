#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "link_port.h"

#ifdef __cplusplus
extern "C" {
#endif

// Default 2-wire pinout on ESP32-WROOM-32 (avoids flash GPIO6-11 & strapping pins 0,2,5,12,15)
#define PHY_TX_DATA_PIN 18
#define PHY_TX_CLK_PIN  19
#define PHY_RX_DATA_PIN 22
#define PHY_RX_CLK_PIN  23

#define PHY_CPU_FREQ_MHZ 240U
#define PHY_FAST_HOLD_NOPS 34
#define PHY_US_TO_CYCLES(us) ((uint32_t)(us) * PHY_CPU_FREQ_MHZ)

typedef struct {
    uint8_t data_pin;
    uint8_t clk_pin;
    uint32_t data_mask;
    uint32_t clk_mask;
    uint32_t both_mask;
    portMUX_TYPE spinlock;     // Per-bus spinlock so Core 0 and Core 1 never contend
} phy_bus_t;

typedef struct {
    uint32_t setup_cycles;     // Delay after setting DATA before toggling CLK
    uint32_t hold_cycles;      // Delay after toggling CLK before next bit
    bool fixed_spacing;        // Fast payload: fixed 4 NOP setup and hold_cycles NOPs
    uint32_t turnaround_us;    // Guard time when reversing half-duplex bus direction
    uint32_t bit_timeout_us;   // Max wait for a single bit edge mid-frame
} phy_timing_t;

void phy_init_bus(phy_bus_t *bus, uint8_t data_pin, uint8_t clk_pin);
void phy_bus_acquire(const phy_bus_t *bus);
void phy_bus_release(const phy_bus_t *bus);
void phy_enter_critical(phy_bus_t *bus);
void phy_exit_critical(phy_bus_t *bus);

void phy_tx_bytes(phy_bus_t *bus, const uint8_t *buf, size_t len,
                  const phy_timing_t *timing);

bool phy_rx_hunt_sync(const phy_bus_t *bus, uint16_t sync_word,
                      uint32_t timeout_us, uint32_t *out_clk_state);

bool phy_rx_bytes(phy_bus_t *bus, uint8_t *buf, size_t len,
                  uint32_t *io_clk_state, const phy_timing_t *timing,
                  bool critical_section);
void phy_wait_line_idle(const phy_bus_t *bus, uint32_t idle_us, uint32_t max_wait_us);
uint8_t phy_read_raw_pins(const phy_bus_t *bus);
void phy_set_raw_pins(const phy_bus_t *bus, bool data_high, bool clk_high);

#ifdef __cplusplus
}
#endif
