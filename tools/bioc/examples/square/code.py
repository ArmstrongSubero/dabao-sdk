# code.py: 200 kHz square wave on PB2 from CircuitPython
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Copy bio_square.py beside this file on the CIRCUITPY drive.

import board
import baobio

from bio_square import bio_square

BIO_PIN = 2

core = baobio.Core(0, bio_square, frequency=400_000, pins=(board.PB2,))
core.start()
core.write(0, 1 << BIO_PIN)

print("square wave running on PB2 at", core.frequency // 2, "Hz")
