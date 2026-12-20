#include <stdint.h>
#include <stdio.h>
#include <sys/types.h>

#include "i2c.h"
#include "oled.h"
#include "reg.h"
#include "startup.h"
#include "text.h"
#include "uart.h"
#include "utils.h"

#define TRIG_PIN 2u
#define ECHO_PIN 3u

#define SPEED_OF_SOUND 343u // mm/ms or also m/s, in air at 20 degrees, here for reference

#define NUM_SAMPLE 8
#define NUM_SAMPLE_PER_DISTANCE 5
#define NEXT_ECHO_DELAY 60 // ms

static const uint32_t distances[NUM_SAMPLE] = {15, 13, 11, 10, 8, 6, 5, 4}; // in cm, y
static uint32_t times[NUM_SAMPLE];                                          // t
static uint32_t measurements[NUM_SAMPLE_PER_DISTANCE];

static void pins_init(void) {
    PADS_BANK0_GPIO(TRIG_PIN) &= ~(1 << 8);
    SIO_GPIO_OE_SET |= 1 << TRIG_PIN;

    PADS_BANK0_GPIO(ECHO_PIN) &= ~(1 << 8);
    PADS_BANK0_GPIO(ECHO_PIN) |= 1 << 6;

    IO_BANK0_CTRL_GPIO(TRIG_PIN) = 0x05;
    IO_BANK0_CTRL_GPIO(ECHO_PIN) = 0x05;
}

static uint32_t total_cycles(void) {
    SIO_GPIO_OUT |= 1 << TRIG_PIN;
    delay_us(10);
    SIO_GPIO_OUT &= ~(1 << TRIG_PIN);

    uint32_t echo_rise_at = 0;
    while (!(SIO_GPIO_IN & (1 << ECHO_PIN)));
    echo_rise_at = cycles();
    while (SIO_GPIO_IN & (1 << ECHO_PIN));

    return cycles() - echo_rise_at;
}

static uint64_t sum(const uint32_t *data, uint32_t len) {
    uint32_t sum = 0;
    for (uint32_t i = 0; i < len; i++) sum += data[i];

    return sum;
}

static float sample_mean(const uint32_t *data, uint32_t len) {
    return (float)sum(data, len) / len;
}

static float param_beta1() {
    uint64_t xy = 0;
    for (uint32_t i = 0; i < NUM_SAMPLE; i++) xy += times[i] * distances[i];

    uint64_t xx = 0;
    for (uint32_t i = 0; i < NUM_SAMPLE; i++) xx += times[i] * times[i];

    int64_t numerator = NUM_SAMPLE * xy - sum(times, NUM_SAMPLE) * sum(distances, NUM_SAMPLE);
    int64_t denominator = NUM_SAMPLE * xx - (sum(times, NUM_SAMPLE) * sum(times, NUM_SAMPLE));

    return (float)numerator / denominator;
}

static float param_beta0() {
    return sample_mean(distances, NUM_SAMPLE) - param_beta1() * sample_mean(times, NUM_SAMPLE);
}

/* Performs insertion sort on the `uint32_t *data` modifying it. */
static void insertion_sort(uint32_t *data, uint32_t len) {
    for (uint32_t i = 0; i < len; i++) {
        uint32_t key = data[i];
        int32_t j = i - 1;
        while (j >= 0 && data[j] > key) {
            data[j + 1] = data[j];
            j--;
        }
        data[j + 1] = key;
    }
}

int main(void) {
    pico_init();
    pins_init();

    oled_test();

    char buf[255];

    for (uint32_t i = 0; i < NUM_SAMPLE; i++) {
        snprintf(buf,
                 sizeof(buf),
                 "Place the object at distance %lu cm, then press enter: \n",
                 distances[i]);
        text_draw_string(0, 0, buf);
        oled_blit();

        uart_flush();
        char c = uart_getchar();
        while (c != '\r') {
            snprintf(buf,
                     sizeof(buf),
                     "Unkown key pressed!\nPlace the object at distance %lu cm, then press enter: ",
                     distances[i]);
            oled_clear();
            text_draw_string(0, 0, buf);
            oled_blit();

            c = uart_getchar();
        }

        for (uint32_t j = 0; j < NUM_SAMPLE_PER_DISTANCE; j++) {
            measurements[j] = total_cycles();
            delay_ms(NEXT_ECHO_DELAY);
        }

        insertion_sort(measurements, NUM_SAMPLE_PER_DISTANCE);
        times[i] = measurements[(NUM_SAMPLE_PER_DISTANCE - 1) / 2]; // median
        snprintf(buf,
                 sizeof(buf),
                 "%lu cm: %lu cycles",
                 (unsigned long)distances[i],
                 (unsigned long)times[i]);
        oled_clear();
        text_draw_string(0, 0, buf);
        oled_blit();
        delay_ms(1000);
    }

    const float k = param_beta1();
    const float m = param_beta0();
    const float speed = 2 * k * CLK_SYS_HZ / 100;

    // For testing
    // const float k = 0.00134f;
    // const float m = -0.43499f;
    // const float speed = 321.007;

    while (1) {
        oled_clear();

        snprintf(buf, sizeof(buf), "Matched Line:\nd = %.5f * t %+.5f", k, m);
        text_draw_string(0, 0, buf);

        snprintf(buf, sizeof(buf), "Estimated Speed of Sound: %g m/s", speed);
        text_draw_string(0, 3 * LINE_HEIGHT, buf);

        snprintf(buf, sizeof(buf), "Distance: %.1f cm", k * total_cycles() + m);
        text_draw_string(0, 6 * LINE_HEIGHT, buf);

        oled_blit();
        delay_ms(NEXT_ECHO_DELAY);
    };
}
