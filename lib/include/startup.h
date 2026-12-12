#pragma once

/*
 * clk_sys frequency. startup.c parks clk_ref and clk_sys on the 12 MHz crystal
 * with no PLL in the path, so mcycle advances 12 000 000 times a second. Change
 * both together if a PLL is ever introduced.
 */
#define CLK_SYS_HZ 12000000u
