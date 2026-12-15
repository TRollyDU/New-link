#pragma once

#ifdef LINK_HOST_TEST
#include "sim_port.h"
#else
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"
#include "esp_attr.h"
#include "esp_rom_crc.h"
#include "esp_rom_sys.h"
#include "soc/gpio_reg.h"
#include "soc/soc.h"

#define PHY_NOPS(n) PHY_NOPS_LITERAL(n)
#define PHY_NOPS_LITERAL(n) __asm__ __volatile__(".rept " #n "\n nop.n\n .endr\n" ::: "memory")

static inline uint32_t IRAM_ATTR phy_get_ccount(void)
{
    uint32_t ccount;
    __asm__ __volatile__("rsr %0, ccount" : "=a"(ccount));
    return ccount;
}

static inline void IRAM_ATTR phy_delay_cycles(uint32_t cycles)
{
    // The smallest configured delay is four cycles, including branch overhead.
    if (cycles <= 4U) {
        __asm__ __volatile__("nop; nop;");
        return;
    }
    uint32_t start = phy_get_ccount();
    while ((uint32_t)(phy_get_ccount() - start) < cycles) {
        __asm__ __volatile__("nop");
    }
}
#endif
