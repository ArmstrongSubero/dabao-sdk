# code.py: runs double.c on BIO core 1 from CircuitPython
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Copy bio_double.py beside this file on the CIRCUITPY drive.

import baobio

from bio_double import bio_double

core = baobio.Core(1, bio_double)
core.start()

for value in (7, 14, 21, 28, 35):
    core.write(0, value)
    print(value, "in,", core.read(1), "out")

core.deinit()
