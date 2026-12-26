# code.py: three Python functions on three BIO cores
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Cores 0 and 1 blink PB2 and PB3. Core 2 counts the rising edges on
# both pins for 19 ms and puts the two counts. Run python bioc.py
# code.py, then copy code.py, biocores.py and biorun.py to the
# CIRCUITPY drive.

import biorun

FAST_PIN = 2
SLOW_PIN = 3
WATCH_MS = 19


def blink(pin, half_ms):
    while True:
        high(pin)
        pause(half_ms)

        low(pin)
        pause(half_ms)


def watch(first, second, clocks):
    start = mark()
    last = 0
    first_edges = 0
    second_edges = 0

    while since(start) < clocks:
        now = pins_read()
        rose = now & ~last

        if rose & (1 << first):
            first_edges += 1

        if rose & (1 << second):
            second_edges += 1

        last = now

    put(first_edges)
    put(second_edges)


biorun.run(blink, 0, FAST_PIN, 1)
biorun.run(blink, 1, SLOW_PIN, 2)
biorun.run(watch, 2, FAST_PIN, SLOW_PIN, biorun.ms(WATCH_MS))

a = biorun.get(2)
b = biorun.get(2)

print("cores: %d and %d edges" % (a, b))

biorun.stop_all()
