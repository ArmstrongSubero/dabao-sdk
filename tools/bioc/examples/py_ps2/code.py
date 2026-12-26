# code.py: PS/2 keyboard on core 0, clock on PB2 and data on PB3
# Use a level converter, a keyboard runs at 5 V.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import biorun

CLOCK_PIN = 2
DATA_PIN = 3
KEYS = 6


def falling(clock, limit):
    start = mark()

    while sample(clock) == 0:
        if since(start) > limit:
            return 0

    while sample(clock):
        if since(start) > limit:
            return 0

    return 1


def keyboard(clock, data):
    release(clock)
    release(data)

    while True:
        frame = 0
        count = 0

        while count < 11:
            if falling(clock, ms(2)) == 0:
                frame = 0
                count = 0
                continue

            frame = (frame >> 1) | (sample(data) << 10)
            count += 1

        put(frame)


def good(frame):
    ones = 0

    for i in range(1, 10):
        ones += (frame >> i) & 1

    return (frame & 1) == 0 and (frame >> 10) == 1 and (ones & 1) == 1


biorun.run(keyboard, 0, CLOCK_PIN, DATA_PIN)

print("type on the PS/2 keyboard")

codes = []

while len(codes) < KEYS:
    frame = biorun.get(0)

    if good(frame):
        codes.append("%02X" % ((frame >> 1) & 0xFF))

print("ps2:", " ".join(codes))

biorun.stop_all()
