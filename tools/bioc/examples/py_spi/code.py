# code.py: SPI master in all four modes, clock on PB2 and data out on PB3
# Reads PB3 back, so every byte returns. Give a device's data out pin as the
# third argument and leave spi_listen out.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import biorun

SCK_PIN = 2
MOSI_PIN = 3
MISO_PIN = 3
CLOCK_HZ = 500_000


def spi(sck, mosi, miso, mode):
    idle = mode >> 1
    late = mode & 1

    drive(sck, idle)

    while True:
        out = get()
        value = 0

        for i in range(8):
            if late:
                drive(sck, idle ^ 1)
                drive(mosi, (out >> 7) & 1)
                tick()

                drive(sck, idle)
                value = (value << 1) | sample(miso)
                tick()
            else:
                drive(mosi, (out >> 7) & 1)
                tick()

                drive(sck, idle ^ 1)
                value = (value << 1) | sample(miso)
                tick()

                drive(sck, idle)

            out <<= 1

        put(value)


def spi_listen(sck, mosi, mode):
    idle = mode >> 1
    rising = (mode >> 1) == (mode & 1)

    while sample(sck) != idle:
        pass

    while True:
        value = 0

        for i in range(8):
            if rising:
                wait_rise(sck)
            else:
                wait_fall(sck)

            value = (value << 1) | sample(mosi)

        put(value)


def exchange(mode, data):
    good = 0

    biorun.run_every(spi, 0, 2 * CLOCK_HZ, SCK_PIN, MOSI_PIN, MISO_PIN, mode)
    biorun.run(spi_listen, 1, SCK_PIN, MOSI_PIN, mode)

    for out in data:
        biorun.put(0, out)

        if biorun.get(0) == out and biorun.get(1) == out:
            good += 1

    return good


data = (0xA5, 0x3C, 0x00, 0xFF, 0x81, 0x7E)
good = 0

for mode in range(4):
    got = exchange(mode, data)
    print("mode %d: %d of %d" % (mode, got, len(data)))
    good += got

print("spi: %d of %d" % (good, 4 * len(data)))

biorun.stop_all()
