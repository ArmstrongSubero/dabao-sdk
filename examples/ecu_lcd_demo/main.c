/*
 * ecu_lcd_demo
 * Armstrong Subero
 * Shows the cluster screen without a CAN bus, to check the panel wiring
 *
 * Wiring
 *   SCK PC0, MOSI PC1, CS PC3, RS (DC) PB2, RST PB3
 *   VCC and BLK to 3V3, GND to GND
 */

#include "bao.h"
#include "cluster_display.h"

#ifndef DEMO_SCALE
#define DEMO_SCALE 1u
#endif

int main(void)
{
    uint32_t start;

    bao_init();
    mini_printf("\r\nBao ECU cluster screen demo\r\n");
    display_init();
    mini_printf("screen drawn\r\n");
    start = (uint32_t)millis();

    while (1) {
        uint32_t t = ((uint32_t)millis() - start) * DEMO_SCALE;
        uint32_t phase = (t / 40u) % 360u;
        uint32_t kmh = (phase < 180u) ? phase : 360u - phase;
        uint32_t stage = (t / 3000u) % 5u;

        display_want.speed_kmh = kmh;
        display_want.rpm = 800u + kmh * 35u;
        display_want.odometer_km = 48213u + t / 500u;
        display_want.lamps = (1u << ((t / 1000u) % 6u)) & 0x1Fu;
        display_want.band = stage;
        display_want.band_arg = (stage == BAND_SAFE) ? 0x10Bu : 3u;
        display_step();
    }
}
