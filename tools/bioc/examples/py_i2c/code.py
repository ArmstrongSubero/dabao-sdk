# code.py: I2C master on core 0 and a small device on core 1, written in Python
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Wiring
#   PB2 (SDA) --> PB4, 4.7 k to 3.3 V
#   PB3 (SCL) --> PB5, 4.7 k to 3.3 V
# Leave i2c_device out when a real part is connected.
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import time
import biorun

SDA_PIN = 2
SCL_PIN = 3
DEV_SDA = 4
DEV_SCL = 5
BUS_HZ = 100_000
DEVICE = 0x48
NOBODY = 0x20
READ = 0x80000000
NACK = 0x100
DEV_START = 0x100
DEV_STOP = 0x200


def i2c_start(sda, scl):
    release(sda)
    tick()

    release(scl)
    tick()

    drive(sda, 0)
    tick()

    drive(scl, 0)
    tick()


def i2c_stop(sda, scl):
    drive(sda, 0)
    tick()

    release(scl)
    tick()

    release(sda)
    tick()


def i2c_bit(sda, scl, out):
    if out:
        release(sda)
    else:
        drive(sda, 0)

    tick()
    release(scl)
    tick()

    level = sample(sda)
    tick()

    drive(scl, 0)
    tick()

    return level


def i2c_send(sda, scl, byte):
    for i in range(8):
        i2c_bit(sda, scl, (byte >> 7) & 1)
        byte <<= 1

    return i2c_bit(sda, scl, 1)


def i2c_receive(sda, scl, last):
    byte = 0

    for i in range(8):
        byte = (byte << 1) | i2c_bit(sda, scl, 1)

    i2c_bit(sda, scl, last)

    return byte


def i2c(sda, scl):
    release(sda)
    release(scl)

    while True:
        job = get()
        address = (job >> 16) & 0x7F
        reg = (job >> 8) & 0xFF

        i2c_start(sda, scl)
        refused = i2c_send(sda, scl, address << 1)
        refused |= i2c_send(sda, scl, reg)

        if job & READ:
            i2c_start(sda, scl)
            refused |= i2c_send(sda, scl, (address << 1) | 1)
            answer = i2c_receive(sda, scl, 1)
        else:
            refused |= i2c_send(sda, scl, job & 0xFF)
            answer = 0

        i2c_stop(sda, scl)

        if refused:
            put(NACK)
        else:
            put(answer)


def dev_bit(sda, scl):
    wait_high(scl)
    bit = sample(sda)

    while sample(scl):
        if sample(sda) != bit:
            if bit:
                return DEV_START

            return DEV_STOP

    return bit


def dev_byte(sda, scl):
    byte = 0

    for i in range(8):
        bit = dev_bit(sda, scl)

        if bit > 1:
            return bit

        byte = (byte << 1) | bit

    return byte


def dev_out(sda, scl, bit):
    if bit:
        release(sda)
    else:
        drive(sda, 0)

    wait_high(scl)
    wait_low(scl)
    release(sda)


def i2c_device(sda, scl):
    regs = [0x11, 0x22, 0x33, 0x44]
    pointer = 0
    byte = DEV_STOP

    release(sda)
    release(scl)

    while True:
        first = 1

        while byte != DEV_START:
            byte = dev_bit(sda, scl)

        wait_low(scl)
        byte = dev_byte(sda, scl)

        if byte > 0xFF or (byte >> 1) != DEVICE:
            continue

        dev_out(sda, scl, 0)

        if byte & 1:
            value = regs[pointer & 3]

            for i in range(8):
                dev_out(sda, scl, (value >> 7) & 1)
                value <<= 1

            byte = DEV_STOP
            continue

        while True:
            byte = dev_byte(sda, scl)

            if byte > 0xFF:
                break

            if first:
                pointer = byte
                first = 0
            else:
                regs[pointer & 3] = byte
                pointer += 1

            dev_out(sda, scl, 0)


def i2c_write(address, reg, value):
    biorun.put(0, (address << 16) | (reg << 8) | value)

    return biorun.get(0)


def i2c_read(address, reg):
    biorun.put(0, READ | (address << 16) | (reg << 8))

    return biorun.get(0)


biorun.run_every(i2c, 0, 4 * BUS_HZ, SDA_PIN, SCL_PIN)
biorun.run(i2c_device, 1, DEV_SDA, DEV_SCL)
time.sleep(0.01)

a = i2c_read(DEVICE, 0)
b = i2c_write(DEVICE, 2, 0x5A)
c = i2c_read(DEVICE, 2)
d = i2c_write(NOBODY, 0, 0)

print("register 0 reads 0x%02x" % a)
print("write gives 0x%x, register 2 reads 0x%02x" % (b, c))
print("write to an empty address gives 0x%x" % d)

good = (a == 0x11) + (b == 0) + (c == 0x5A) + (d == NACK)

print("i2c: %d of 4" % good)

biorun.stop_all()
