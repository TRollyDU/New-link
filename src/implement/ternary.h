#pragma once

#include "phy.h"

// Only the data body uses ternary transitions. Both ends start at 00.
#define TERNARY_LEVEL 9U
void ternary_init(void);
void ternary_send(const uint8_t *data, size_t len);
bool ternary_receive(uint8_t *data, size_t len);
