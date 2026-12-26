# code.py: Servo pulse on PB2 from core 0, measured by core 1
# The width is word 0 of the shared memory.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import biorun

SERVO_PIN = 2
WIDTH = 0

shared = biorun.Shared(4)


def servo(pin):
    frame = mark()

    while True:
        pulse(pin, us(shared[WIDTH]))

        until(frame, ms(20))
        frame += ms(20)


def measure(pin):
    while True:
        put(width(pin, 1) // us(1))


def settle():
    while biorun.has(1):
        biorun.get(1)

    biorun.get(1)

    return biorun.get(1)


shared[WIDTH] = 1500

biorun.run(servo, 0, SERVO_PIN)
biorun.run(measure, 1, SERVO_PIN)

first = settle()

shared[WIDTH] = 1000

second = settle()

print("servo: %d us then %d us" % (first, second))

biorun.stop_all()
