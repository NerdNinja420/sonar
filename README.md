# sonar

Measures distance with an HC-SR04 ultrasonic sensor and calibrates it with least squares, running
bare-metal on the RISC-V cores of a Raspberry Pi Pico 2 W. No SDK.

## Wiring

| Pico 2 W        | Connects to                    |
| --------------- | ------------------------------ |
| GPIO 0 / GPIO 1 | UART TX / RX                   |
| GPIO 2          | HC-SR04 TRIG                   |
| GPIO 3          | HC-SR04 ECHO                   |
| GPIO 4 / GPIO 5 | OLED SDA / SCL (SSD1306, 0x3C) |
| VBUS            | HC-SR04 VCC (5 V)              |
| GND             | HC-SR04 GND and OLED GND       |

ECHO outputs 5 V, which the RP2350's GPIOs tolerate while the chip is powered. Powered from VBUS,
the sensor and the Pico turn on together, so ECHO can go straight to GPIO 3.

## Build and flash

Needs `riscv64-elf-gcc`, `riscv64-elf-newlib` and `openocd-raspberrypi-git`.

```sh
make
make flash
make monitor
```

## License

MIT
