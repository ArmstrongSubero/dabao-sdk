# code.py: 1-Wire master on core 0 and a small device on core 1
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Wiring
#   PB2 --> PB4, 4.7 k to 3.3 V
# Leave ow_device out when a real part is connected.
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import time
import biorun

BUS_PIN = 2
DEV_PIN = 4

RESET = 0x100
WRITE = 0x200
READ = 0x300

READ_NUMBER = 0x33
KEEP = 0x0F
GIVE = 0xAA

SAW_RESET = 2
NUMBER = (0x28, 0x4A, 0x1C, 0x77, 0x91, 0x04, 0x02, 0x34)


def ow_reset(pin):
    drive(pin, 0)
    wait_clocks(us(480))

    release(pin)
    wait_clocks(us(70))

    there = sample(pin) == 0

    wait_clocks(us(410))

    return there


def ow_write_bit(pin, bit):
    start = mark()

    drive(pin, 0)

    if bit:
        until(start, us(6))
    else:
        until(start, us(60))

    release(pin)
    until(start, us(70))


def ow_read_bit(pin):
    start = mark()

    drive(pin, 0)
    until(start, us(6))

    release(pin)
    until(start, us(15))

    bit = sample(pin)

    until(start, us(70))

    return bit


def onewire(pin):
    release(pin)

    while True:
        job = get()

        if job == RESET:
            put(ow_reset(pin))
        elif job == READ:
            byte = 0

            for i in range(8):
                byte |= ow_read_bit(pin) << i

            put(byte)
        else:
            for i in range(8):
                ow_write_bit(pin, (job >> i) & 1)

            put(0)


def dev_slot(pin):
    wait_high(pin)
    wait_low(pin)

    start = mark()

    until(start, us(30))

    bit = sample(pin)

    while sample(pin) == 0:
        if since(start) > us(300):
            wait_high(pin)

            return SAW_RESET

    return bit


def dev_take(pin):
    byte = 0

    for i in range(8):
        bit = dev_slot(pin)

        if bit == SAW_RESET:
            return 0x100

        byte |= bit << i

    return byte


def dev_give(pin, byte):
    for i in range(8):
        wait_high(pin)
        wait_low(pin)

        start = mark()

        if ((byte >> i) & 1) == 0:
            drive(pin, 0)
            until(start, us(30))
            release(pin)

        until(start, us(45))


def ow_device(pin):
    kept = [0] * 4
    byte = 0

    release(pin)

    while True:
        while byte != 0x100:
            byte = dev_take(pin)

        wait_clocks(us(30))
        drive(pin, 0)
        wait_clocks(us(120))
        release(pin)

        byte = dev_take(pin)

        if byte == READ_NUMBER:
            for i in range(8):
                dev_give(pin, NUMBER[i])
        elif byte == KEEP:
            for i in range(4):
                byte = dev_take(pin)

                if byte == 0x100:
                    break

                kept[i] = byte
        elif byte == GIVE:
            for i in range(4):
                dev_give(pin, kept[i])


def bus(job):
    biorun.put(0, job)

    return biorun.get(0)


biorun.run(onewire, 0, BUS_PIN)
biorun.run(ow_device, 1, DEV_PIN)
time.sleep(0.01)

there = bus(RESET)
bus(WRITE | READ_NUMBER)
number = [bus(READ) for i in range(8)]

bus(RESET)
bus(WRITE | KEEP)

for value in (0xDE, 0xAD, 0xBE, 0xEF):
    bus(WRITE | value)

bus(RESET)
bus(WRITE | GIVE)
back = [bus(READ) for i in range(4)]

print("device answers the reset:", there)
print("number:", " ".join("%02X" % v for v in number))
print("kept:", " ".join("%02X" % v for v in back))

good = (there == 1) + (tuple(number) == NUMBER) \
    + (back == [0xDE, 0xAD, 0xBE, 0xEF])

print("onewire: %d of 3" % good)

biorun.stop_all()
