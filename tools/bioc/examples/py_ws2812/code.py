# code.py: WS2812 LEDs on PB2 from core 0, one GRB word per LED
# ws_listen plays the LED, leave it out when a strip is connected.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import biorun

LED_PIN = 2
LEDS = 8

BIT = 875
ZERO_HIGH = 280
ONE_HIGH = 560
MIDDLE = 420
LATCH_US = 300

pixels = biorun.Shared(LEDS)


def ws2812(pin):
    drive(pin, 0)

    while True:
        count = get()
        start = mark()

        for led in range(count):
            grb = pixels[led]

            for i in range(24):
                if grb & 0x800000:
                    high_for = ONE_HIGH
                else:
                    high_for = ZERO_HIGH

                drive(pin, 1)
                until(start, high_for)

                drive(pin, 0)
                start += BIT
                until(start, 0)

                grb <<= 1

        wait_clocks(us(LATCH_US))
        put(count)


def ws_listen(pin):
    while True:
        value = 0

        for i in range(24):
            value = (value << 1) | (width(pin, 1) > MIDDLE)

        put(value)


def show(colours):
    for led, colour in enumerate(colours):
        pixels[led] = colour

    biorun.put(0, len(colours))

    seen = [biorun.get(1) for colour in colours]

    biorun.get(0)

    return seen


biorun.run(ws2812, 0, LED_PIN)
biorun.run(ws_listen, 1, LED_PIN)

colours = (0xFF0000, 0x00FF00, 0x0000FF, 0x123456, 0xABCDEF, 0x000000,
           0xFFFFFF, 0x800001)
seen = show(colours)
good = 0

for sent, got in zip(colours, seen):
    print("0x%06x sent, 0x%06x seen" % (sent, got))

    if sent == got:
        good += 1

print("ws2812: %d of %d" % (good, len(colours)))

biorun.stop_all()
