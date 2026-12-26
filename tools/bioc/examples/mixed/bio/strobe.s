# strobe.s: square wave in assembly, half the quantum frequency
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# FIFO 0 from the main CPU, once: the pin mask.

    addi  x5, x16, 0
    addi  x26, x5, 0
    addi  x24, x5, 0
    xori  x6, x5, -1
loop:
    addi  x22, x5, 0
    addi  x20, x0, 0
    addi  x23, x6, 0
    addi  x20, x0, 0
    jal   x0, loop
