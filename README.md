# sonar

Measures distance with an HC-SR04 by fitting echo times to known distances with least squares.
Bare-metal RISC-V on a Raspberry Pi Pico 2 W. No SDK.

![Fitted line, speed of sound and distance on the OLED](demo/oled.jpg)

## How it works

1. Place an object at known distances and press Enter at each one.
2. Least squares fits `d = k * t + m`, with `t` the echo time in CPU cycles.
3. Every reading after that goes through the same line.
4. As a check, `2 * k` times the clock rate gives the speed of sound, in cm/s. The further it is from
   343 m/s, the less accurate the fit.

```
Matched Line: d = 0.00129893 * t + 0.316682
Estimated Speed of Sound (in m/s): 311.742
```

## Wiring

| Pico 2 W        | Connects to                    |
| --------------- | ------------------------------ |
| GPIO 0 / GPIO 1 | UART TX / RX                   |
| GPIO 2          | HC-SR04 TRIG                   |
| GPIO 3          | HC-SR04 ECHO                   |
| GPIO 4 / GPIO 5 | OLED SDA / SCL (SSD1306, 0x3C) |
| VBUS            | HC-SR04 VCC (5 V)              |
| GND             | HC-SR04 GND and OLED GND       |

## Build and flash

Needs `riscv64-elf-gcc`, `riscv64-elf-newlib` and `openocd-raspberrypi-git`.

```sh
make
make flash
make monitor
```

## License

MIT
