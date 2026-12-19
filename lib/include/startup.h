#pragma once
#include "utils.h" // IWYU pragma: export

/*
 * Reset handler and C runtime setup for RP2350 Hazard3 (RV32IMAC).
 *
 * Part of libpico.a, which every project links. The other headers it installs:
 *
 *   utils.h  cycle counter and delays
 *   reg.h    GPIO registers
 *   uart.h   UART0
 *   i2c.h    I2C0
 *   oled.h   SSD1306 OLED
 */

/*
 * clk_sys frequency. startup.c parks clk_ref and clk_sys on the 12 MHz crystal
 * with no PLL in the path, so mcycle advances 12 000 000 times a second. Change
 * both together if a PLL is ever introduced.
 */
#define CLK_SYS_HZ 12000000u
