#pragma once

#include <stdint.h>
#include <stddef.h>

typedef int portMUX_TYPE;
#define IRAM_ATTR
#define DRAM_ATTR
#define PHY_NOPS(n) ((void)0)
#define portENTER_CRITICAL(mux) ((void)(mux))
#define portEXIT_CRITICAL(mux) ((void)(mux))
#define esp_rom_delay_us(us) ((void)(us))
#define phy_delay_cycles(n) ((void)(n))

enum { GPIO_OUT_REG, GPIO_OUT_W1TS_REG, GPIO_OUT_W1TC_REG, GPIO_IN_REG };

uint32_t phy_get_ccount(void);
uint32_t esp_rom_crc32_le(uint32_t seed, const uint8_t *data, size_t len);
uint32_t sim_read(int reg);
void sim_write(int reg, uint32_t value);

#define REG_READ(reg) sim_read(reg)
#define REG_WRITE(reg, value) sim_write(reg, value)
