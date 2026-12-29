#pragma once
#include <stdbool.h>
#include <stdint.h>
struct button_state { bool raw, stable, armed; uint32_t changed, pressed; };
void button_state_init(struct button_state *state, bool down, uint32_t now);
bool button_state_update(struct button_state *state, bool down, uint32_t now);
