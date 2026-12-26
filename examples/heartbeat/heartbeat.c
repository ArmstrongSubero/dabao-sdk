/*
 * heartbeat.c
 * Blink an LED from the D11CTIME heartbeat bit
 *
 * Wiring
 *   PB1  --> LED --> 330R --> GND
 *   PB14 --> USB-serial RX
 */

#include "bao.h"
#include "hardware/regs/timer.h"


int main(void)
{
    bao_init();

    gpio_init(GPIO_PORT_B, 1);
    gpio_set_dir(GPIO_PORT_B, 1, true);

    mini_printf("\r\nD11CTIME Heartbeat Demo\r\n\r\n");

    /* ACLK is 350 MHz, toggle twice a second */
    uint32_t interval = ACLK_HZ / 2;  /* 2 Hz toggle = 1 Hz blink */
    D11CTIME_CONTROL = interval;

    mini_printf("Interval: %u ACLK cycles\r\n", interval);
    mini_printf("Expected toggle rate: 2 Hz\r\n\r\n");

    uint32_t last_beat = D11CTIME_HEARTBEAT & 1;
    uint32_t count = 0;

    while (1) {
        uint32_t beat = D11CTIME_HEARTBEAT & 1;
        if (beat != last_beat) {
            last_beat = beat;
            gpio_toggle(GPIO_PORT_B, 1);
            count++;
            mini_printf("beat %u (heartbeat=%u)\r\n", count, beat);
        }
    }
}
