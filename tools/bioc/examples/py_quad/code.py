# code.py: Quadrature encoder counter on core 1, PB2 and PB3
# quad_turn plays the encoder, leave it out when one is connected.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import biorun

A_PIN = 2
B_PIN = 3
STEP_US = 20
BACK = 0x80000000

MOVES = (0, 1, 0xFFFFFFFF, 0,
         0xFFFFFFFF, 0, 0, 1,
         1, 0, 0, 0xFFFFFFFF,
         0, 0xFFFFFFFF, 1, 0)
PHASES = (0, 1, 3, 2)

place = biorun.Shared(1)


def quad_count(a, b):
    position = 0
    last = sample(a) | (sample(b) << 1)

    while True:
        now = sample(a) | (sample(b) << 1)

        if now != last:
            position += MOVES[(last << 2) | now]
            place[0] = position
            last = now


def quad_turn(a, b):
    phase = 0

    drive(a, 0)
    drive(b, 0)

    while True:
        job = get()
        steps = job & 0xFFFFFF

        for i in range(steps):
            if job & BACK:
                phase = (phase - 1) & 3
            else:
                phase = (phase + 1) & 3

            drive(a, PHASES[phase] & 1)
            drive(b, PHASES[phase] >> 1)
            wait_clocks(us(STEP_US))

        put(steps)


def turn(steps):
    if steps < 0:
        biorun.put(0, BACK | -steps)
    else:
        biorun.put(0, steps)

    biorun.get(0)


def position():
    value = place[0]

    if value & 0x80000000:
        value -= 1 << 32

    return value


biorun.run(quad_turn, 0, A_PIN, B_PIN)
biorun.run(quad_count, 1, A_PIN, B_PIN)

good = 0
expect = 0

for steps in (100, -30, 7, -200, 123):
    turn(steps)
    expect += steps

    print("turned %d, position %d" % (steps, position()))

    if position() == expect:
        good += 1

print("quad: %d of 5" % good)

biorun.stop_all()
