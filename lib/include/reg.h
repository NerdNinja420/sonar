#pragma once
#include <stdint.h>

/* Electrical settings: one register per pin. */
static volatile uint32_t *const PADS_BANK0_BASE = (volatile uint32_t *)0x40038000;

/* Address of GPIO<n>'s register in PADS_BANK0. */
volatile uint32_t *PADS_BANK0_GPIO(uint8_t n);

/* Who controls each pin: a STATUS and a CTRL register per pin. */
static volatile uint32_t *const IO_BANK0_BASE = (volatile uint32_t *)0x40028000;

/* Address of GPIO<n>'s CTRL register in IO_BANK0. */
volatile uint32_t *IO_BANK0_CTRL_GPIO(uint8_t n);

/* Address of GPIO<n>'s STATUS register in IO_BANK0. */
volatile uint32_t *IO_BANK0_STATUS_GPIO(uint8_t n);

/* SIO: one register per job, where bit n is GPIO<n>. Offsets are in bytes, as in the datasheet. */
static volatile uint32_t *const SIO_BASE = (volatile uint32_t *)0xd0000000;

/* Enable Output of every pin: 1 is enabled, 0 is disabled. */
static volatile uint32_t *const SIO_GPIO_OE_SET = SIO_BASE + 14;

/* Set Output Level of every pin: 1 is high, 0 is low. */
static volatile uint32_t *const SIO_GPIO_OUT = SIO_BASE + 4;

/* Read Output level of every pin: 1 is high, 0 is low. */
static volatile uint32_t *const SIO_GPIO_IN = SIO_BASE + 1;
