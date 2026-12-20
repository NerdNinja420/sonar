#pragma once
#include <stdint.h> // IWYU pragma: keep

/*
 * GPIO and reset registers, shared by the drivers and by projects. Each name is the register
 * itself, already dereferenced, so it reads and writes like a variable: `SIO_GPIO_OUT |= 1u << 2`.
 */

#define REG(n) *(volatile uint32_t *)(n)

/* Pads: the electrical settings, one register per pin. Offset 0x00 is VOLTAGE_SELECT. Page 789. */
#define PADS_BANK0_BASE 0x40038000u
#define PADS_BANK0_GPIO(n) REG(PADS_BANK0_BASE + 0x04u + 4u * (n))

/* IO bank: a STATUS and a CTRL register per pin. FUNCSEL in CTRL picks the peripheral. Page 614. */
#define IO_BANK0_BASE 0x40028000u
#define IO_BANK0_STATUS_GPIO(n) REG(IO_BANK0_BASE + 8u * (n))
#define IO_BANK0_CTRL_GPIO(n) REG(IO_BANK0_BASE + 0x04u + 8u * (n))

/*
 * SIO: one register per job, where bit n is GPIO<n>. OUT and OE each have SET, CLR and XOR aliases
 * that only change the bits written as 1. Page 62.
 */
#define SIO_BASE 0xd0000000u
#define SIO_GPIO_IN REG(SIO_BASE + 0x004u)

#define SIO_GPIO_OUT REG(SIO_BASE + 0x010u)
#define SIO_GPIO_OUT_SET REG(SIO_BASE + 0x018u)
#define SIO_GPIO_OUT_CLR REG(SIO_BASE + 0x020u)
#define SIO_GPIO_OUT_XOR REG(SIO_BASE + 0x028u)

#define SIO_GPIO_OE REG(SIO_BASE + 0x030u)
#define SIO_GPIO_OE_SET REG(SIO_BASE + 0x038u)
#define SIO_GPIO_OE_CLR REG(SIO_BASE + 0x040u)
#define SIO_GPIO_OE_XOR REG(SIO_BASE + 0x048u)

/* Resets: one bit per peripheral. RESET holds it in reset, RESET_DONE reads 1 once it runs. Page
 * 506. */
#define RESETS_BASE 0x40020000u
#define RESETS_RESET REG(RESETS_BASE + 0x0u)
#define RESETS_RESET_DONE REG(RESETS_BASE + 0x8u)
