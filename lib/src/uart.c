#include "uart.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#include "reg.h"
#include "startup.h"

/* UART0 registers, an Arm PL011. Listed on page 973. */
#define UART0_BASE 0x40070000u
#define UART0_DR REG(UART0_BASE + 0x000u)
#define UART0_FR REG(UART0_BASE + 0x018u)
#define UART0_IBRD REG(UART0_BASE + 0x024u)
#define UART0_FBRD REG(UART0_BASE + 0x028u)
#define UART0_LCR_H REG(UART0_BASE + 0x02cu)
#define UART0_CR REG(UART0_BASE + 0x030u)

#define TX_PIN 0u // GPIO0
#define RX_PIN 1u // GPIO1

void uart_init(uint32_t baud_rate) {
    // UART0=26, IO_BANK0=6 and PADS_BANK0=9 all held in reset after power-on, but a debug reset
    // leaves them running.
    const uint32_t mask = ((1u << 26) | (1u << 6) | (1u << 9));
    RESETS_RESET |= 1u << 26; // UART0 may not always be in reset.
    RESETS_RESET &= ~mask;
    while ((RESETS_RESET_DONE & mask) != mask); // wait for reset.

    PADS_BANK0_GPIO(RX_PIN) |= 1u << 6; // IE = 1: turn its input on

    PADS_BANK0_GPIO(TX_PIN) &= ~(1u << 8); // ISO = 0, enable the GPIO
    PADS_BANK0_GPIO(RX_PIN) &= ~(1u << 8); // ISO = 0, enable the GPIO

    IO_BANK0_CTRL_GPIO(TX_PIN) = 0x02; // sets FUNCSEL = 2: UART0 controls the pin
    IO_BANK0_CTRL_GPIO(RX_PIN) = 0x02; // sets FUNCSEL = 2: UART0 controls the pin

    UART0_CR = 0; // the divisors and line format may only change while the UART is off

    // divisor = clk_peri / (16 * baud). Times 64 it is 4 * clk_peri / baud, which keeps the
    // fraction in integers: the top bits are IBRD and the low 6 bits FBRD. Adding baud / 2 rounds
    // to nearest.
    const uint32_t divisor_64ths = (4u * CLK_SYS_HZ + baud_rate / 2u) / baud_rate;
    UART0_IBRD = divisor_64ths >> 6;
    UART0_FBRD = divisor_64ths & 0x3fu;

    // IBRD and FBRD only take effect when LCR_H is written, so this comes after them.
    // WLEN = 3 is 8 data bits and FEN = 1 turns the FIFOs on. No parity and 1 stop bit are the zero
    // bits, so this is 8N1.
    UART0_LCR_H = (3u << 5) | (1u << 4);

    UART0_CR = (1u << 9) | (1u << 8) | (1u << 0); // RXE, TXE and UARTEN: receive, send, on
}

void uart_putchar(char c) {
    while (UART0_FR & (1u << 5)); // TXFF: wait for room in the TX FIFO
    UART0_DR = (uint8_t)c;
}

char uart_getchar(void) {
    while (UART0_FR & (1u << 4));    // RXFE: wait for a byte in the RX FIFO
    return (char)(UART0_DR & 0xffu); // bits 11:8 are error flags, not data
}

void uart_flush(void) {
    while (!(UART0_FR & (1u << 4))) uart_getchar(); // until RXFE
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
