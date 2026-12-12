#include "uart.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

/*
 * This file is byte-for-byte identical to the Arm build of the same driver, and
 * that is the point worth internalising: UART0 is not part of either processor.
 * Both processor sockets  -  Cortex-M33 or Hazard3  -  are masters on the same AHB
 * fabric, which bridges to the same APB peripherals at the same physical
 * addresses. Swapping the core changes the instruction set, the trap model and
 * the register file; it changes nothing about a store to 0x40070000.
 *
 * The only architecture-visible requirement is ordering, and volatile plus the
 * RISC-V memory model give us the same guarantee here as on Arm: accesses to a
 * single volatile-qualified I/O location are not reordered against each other.
 */

/* Base addresses (datasheet 2.2.4, Table 13). */
#define RESETS_BASE 0x40020000u
#define IO_BANK0_BASE 0x40028000u
#define PADS_BANK0_BASE 0x40038000u
#define UART0_BASE 0x40070000u

/* Atomic CLR alias  -  hardware clear, safe from both cores and DMA. */
#define ALIAS_CLR 0x3000u

/* RESETS: RESET[n]=1 holds peripheral in reset; poll RESET_DONE[n] after release. */
#define RESETS_RESET_CLR (*(volatile uint32_t *)(RESETS_BASE + ALIAS_CLR + 0x00u))
#define RESETS_RESET_DONE (*(volatile uint32_t *)(RESETS_BASE + 0x08u))

#define RESET_IO_BANK0 (1u << 6)   /* Table 535: bit 6  = IO_BANK0   */
#define RESET_PADS_BANK0 (1u << 9) /* Table 535: bit 9  = PADS_BANK0 */
#define RESET_UART0 (1u << 26)     /* Table 535: bit 26 = UART0      */

/* GPIO_n_CTRL[4:0] = FUNCSEL. FUNCSEL=2 -> GPIO0=UART0 TX, GPIO1=UART0 RX. */
#define IO_BANK0_GPIO_CTRL(n) (*(volatile uint32_t *)(IO_BANK0_BASE + (n) * 8u + 4u))
#define FUNCSEL_UART 2u

/*
 * Pad register. IE (bit 6) must be 1 on RX  -  without it the pad input buffer is
 * gated and the UART peripheral never sees pin state.
 */
#define PADS_BANK0_GPIO(n) (*(volatile uint32_t *)(PADS_BANK0_BASE + 4u + (n) * 4u))
#define PAD_SCHMITT (1u << 1) /* Schmitt trigger  -  rejects slow edges / noise */
#define PAD_PDE (1u << 2)     /* pull-down  -  keeps RX from floating */
#define PAD_DRIVE_4 (1u << 4) /* 4 mA drive strength */
#define PAD_IE (1u << 6)      /* input enable */

/* PL011 UART registers (ARM DDI0183; same offsets in every PL011 instance). */
#define UART0_DR (*(volatile uint32_t *)(UART0_BASE + 0x000u))
#define UART0_FR (*(volatile uint32_t *)(UART0_BASE + 0x018u))
#define UART0_IBRD (*(volatile uint32_t *)(UART0_BASE + 0x024u))
#define UART0_FBRD (*(volatile uint32_t *)(UART0_BASE + 0x028u))
#define UART0_LCR_H (*(volatile uint32_t *)(UART0_BASE + 0x02Cu))
#define UART0_CR (*(volatile uint32_t *)(UART0_BASE + 0x030u))

#define FR_RXFE (1u << 4) /* RX FIFO empty */
#define FR_TXFF (1u << 5) /* TX FIFO full  */

#define LCR_FEN (1u << 4)   /* enable 32-deep TX/RX FIFOs */
#define LCR_WLEN8 (3u << 5) /* 8-bit word length */

#define CR_UARTEN (1u << 0)
#define CR_TXE (1u << 8)
#define CR_RXE (1u << 9)

/* Peripheral clock after startup clock init: XOSC (12 MHz) -> CLK_REF -> CLK_PERI. */
#define PERI_CLK_HZ 12000000u

void uart_init(uint32_t baud_rate) {
    /* 1. Release peripherals from reset.
     *
     * Power-on reset value of RESETS_RESET is 0x1FFFFFFF  -  every peripheral
     * starts held in reset. The atomic CLR alias clears our three bits in a
     * single write with no read-modify-write race. */
    RESETS_RESET_CLR = RESET_IO_BANK0 | RESET_PADS_BANK0 | RESET_UART0;

    /* Poll only GPIO peripherals. UART0's RESET_DONE bit won't set until
     * CLK_PERI is running, which startup.c already enabled before calling us. */
    const uint32_t gpio_mask = RESET_IO_BANK0 | RESET_PADS_BANK0;
    while ((RESETS_RESET_DONE & gpio_mask) != gpio_mask);

    /* 2. Configure GPIO pads (electrical properties).
     *
     * Writing full values rather than relying on reset defaults makes intent clear.
     * Both pins get identical config  -  IE=1 is harmless on TX and mandatory on RX:
     * without IE the pad input buffer is gated to 0 and the UART never sees RX data.
     * Schmitt trigger on RX rejects slow/noisy edges from the wire. */
    PADS_BANK0_GPIO(0) = PAD_SCHMITT | PAD_PDE | PAD_DRIVE_4 | PAD_IE; /* TX */
    PADS_BANK0_GPIO(1) = PAD_SCHMITT | PAD_PDE | PAD_DRIVE_4 | PAD_IE; /* RX */

    /* 3. Route GPIO pins to UART0 via the IO mux (FUNCSEL=2, Table 3 1.2.3).
     *
     * The mux is combinational  -  takes effect immediately. Before this write
     * both pins are FUNCSEL=31 (no function / high-Z). */
    IO_BANK0_GPIO_CTRL(0) = FUNCSEL_UART; /* GPIO0 -> UART0 TX */
    IO_BANK0_GPIO_CTRL(1) = FUNCSEL_UART; /* GPIO1 -> UART0 RX */

    /* 4. Set baud rate divisors.
     *
     * PL011 baud equation: BaudRate = UARTCLK / (16 x (IBRD + FBRD/64))
     *
     * Fixed-point derivation (avoids floating-point):
     *   baud_div = UARTCLK*8 / BaudRate   <- scale by 8 for fractional precision
     *   IBRD     = baud_div >> 7           <- integer part  (/128 = /16 after /8)
     *   FBRD     = ((baud_div & 0x7f) + 1) / 2   <- round fractional bits to 6-bit
     *
     * Example  -  12 MHz, 115200 baud:
     *   baud_div = 96000000 / 115200 = 833
     *   IBRD = 833 >> 7 = 6,  FBRD = (65+1)/2 = 33
     *   actual = 12000000 / (16x(6 + 33/64)) = 115108 baud  (0.08% error)
     *
     * IBRD, FBRD and LCR_H are staging latches  -  they are only committed to the
     * baud generator hardware when LCR_H is written. UARTEN must be 0 first. */
    UART0_CR = 0;

    uint32_t baud_div = (8u * PERI_CLK_HZ) / baud_rate;
    UART0_IBRD = baud_div >> 7;
    UART0_FBRD = ((baud_div & 0x7fu) + 1u) / 2u;

    /* 5. Set line format and commit the staging latches.
     *
     * Writing LCR_H simultaneously: commits IBRD+FBRD into the baud generator,
     * sets 8-bit words (WLEN=3), enables 32-deep FIFOs (FEN=1).
     * PEN=0 STP2=0 -> no parity, 1 stop bit -> 8N1. */
    UART0_LCR_H = LCR_WLEN8 | LCR_FEN;

    /* 6. Enable the UART. UARTEN gates the block clock; TXE/RXE enable each path. */
    UART0_CR = CR_UARTEN | CR_TXE | CR_RXE;
}

void uart_putchar(char c) {
    while (UART0_FR & FR_TXFF); /* spin until TX FIFO has space */
    UART0_DR = (uint32_t)(uint8_t)c;
}

char uart_getchar(void) {
    while (UART0_FR & FR_RXFE); /* spin until RX FIFO has data */
    return (char)(UART0_DR & 0xFFu);
}

void uart_flush(void) {
    while (!(UART0_FR & FR_RXFE)) uart_getchar();
}

void uart_puts(const char *fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    for (const char *p = buf; *p; p++) uart_putchar(*p);
    uart_putchar('\r');
    uart_putchar('\n');
}
