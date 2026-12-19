#pragma once
#include <stdint.h>

/*
 * Low half of mcycle. The counter is 64-bit, split across mcycle/mcycleh on
 * RV32, but the low word alone is enough for interval timing: unsigned
 * subtraction stays correct across the wrap that happens every 2^32 / 12 MHz =
 * 358 s, as long as the interval measured is shorter than that.
 */
uint32_t cycles(void);

/*
 * Busy-wait. Spins on mcycle with the core awake; interrupts are not required
 * and are not enabled by startup.c. Accurate to a few cycles of loop overhead.
 * The argument is bounded by the same 358 s wrap - anything near that is a bug.
 */
void delay_ms(uint32_t ms);

/*
 * Busy-wait. Spins on mcycle with the core awake; interrupts are not required
 * and are not enabled by startup.c. Accurate to a few cycles of loop overhead.
 * The argument is bounded by the same 358 s wrap - anything near that is a bug.
 */
void delay_us(uint32_t us);

/*
 * Initialises `uart`, `i2c` and `oled`.
 */
void pico_init(void);
