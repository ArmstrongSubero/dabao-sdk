# code.py: a C function from cores.c on a BIO core, SPI mode 0 at 1 MHz
# Clock on PB2 and data out on PB3, read back on PB3.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import biorun

from biocores import spi

SCK_PIN = 2
MOSI_PIN = 3
MISO_PIN = 3
CLOCK_HZ = 1_000_000

biorun.run_every(spi, 0, 2 * CLOCK_HZ, SCK_PIN, MOSI_PIN, MISO_PIN)

good = 0
data = (0xA5, 0x3C, 0x00, 0xFF, 0x81, 0x7E)

for out in data:
    biorun.put(0, out)
    back = biorun.get(0)
    print("0x%02x out, 0x%02x in" % (out, back))

    if back == out:
        good += 1

print("spi: %d of %d" % (good, len(data)))

biorun.stop_all()
