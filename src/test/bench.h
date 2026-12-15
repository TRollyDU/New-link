#pragma once

#include "blocks.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/task.h"
#include <inttypes.h>

#define TAG "ADAPT_LINK"
#define HUST_TEST_COUNT        1000U
#define TELEMETRY_INTERVAL_US  2000000LL    // Log every 2 seconds

extern proto_tx_t s_tx;
extern proto_rx_t s_rx;
extern rx_verifier_t s_rx_ver;

bool test_hust(void);
bool test_sizes(uint8_t *block, uint16_t *id);
void run_boot_wiring_check(void);
