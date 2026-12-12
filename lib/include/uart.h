#pragma once
#include <stdint.h>

/*
 * Bare-metal PL011 UART0 driver for RP2350.
 *
 * Pins: GPIO0 = TX, GPIO1 = RX, FUNCSEL = 2.
 * Clock: CLK_PERI from XOSC (12 MHz)  -  startup.c must enable it before uart_init().
 *
 * Typical usage:
 *   uart_init(115200);
 *   uart_putchar('A');
 *   char c = uart_getchar();
 */

/* Configure UART0, GPIO pads, and IO mux. Must be called before any other
 * function. Assumes startup.c has already enabled XOSC and CLK_PERI. */
void uart_init(uint32_t baud_rate);

/* Write one character. Blocks until the TX FIFO has space. */
void uart_putchar(char c);

/* Read one character. Blocks until the RX FIFO has data. */
char uart_getchar(void);

/* Flush the uart buffer */
void uart_flush(void);

/* Format a string and transmit it followed by \r\n. Follows printf conventions.
 * Output is truncated to 255 characters. Floats require -u _printf_float at link time. */
void uart_puts(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
