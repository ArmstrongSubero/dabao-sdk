#!/usr/bin/env python3
#
# test_consts.py: checks the instruction sequences bioc builds for constants
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Every sequence must give the right value, and none of its words may make
# a BIO core wait, read a FIFO or read as a forbidden address.

import os
import random
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

import bioc

REGS = ("ra", "sp", "tp", "t0", "s0", "s1", "a0", "a5")


def run(lines, regs):
    for line in lines:
        op, args = re.match(r"\s*(\S+)\s+(.*)$", line).groups()
        a = args.split(",")

        if op == "lui":
            word = bioc.lui_word(a[0], int(a[1]))
            regs[a[0]] = (int(a[1]) << 12) & 0xFFFFFFFF
        elif op == "addi":
            word = bioc.addi_word(a[0], a[1], int(a[2]))
            regs[a[0]] = (regs[a[1]] + int(a[2])) & 0xFFFFFFFF
        elif op == "slli":
            word = (int(a[2]) << 20) | (bioc.reg_number(a[1]) << 15) \
                | (1 << 12) | (bioc.reg_number(a[0]) << 7) | 0x13
            regs[a[0]] = (regs[a[1]] << int(a[2])) & 0xFFFFFFFF
        else:
            raise AssertionError(line)

        assert bioc.clean(word), "%s gives 0x%08X" % (line, word)

    return regs


def check_load(rd, value):
    regs = run(bioc.load_const(rd, value), {"zero": 0})

    assert regs[rd] == value & 0xFFFFFFFF, hex(value)


def check_add(rd, rs, value):
    base = 0 if rs == "zero" else 0x12345678
    regs = {"zero": 0}
    regs[rs] = base
    regs = run(bioc.add_const(rd, rs, value), regs)

    assert regs[rd] == (base + value) & 0xFFFFFFFF, value


def main():
    rng = random.Random(1)
    count = 0

    for value in range(-2048, 2048):
        for rd in REGS:
            check_load(rd, value)
            check_add(rd, rd, value)
            check_add(rd, "zero", value)
            count += 3

    special = [0x40000000, 0x3FFFFFFF, 0x40040000, 0x4007FFFF, 0x60000000,
               0x6005FFFF, 0x603DA000, 0x603FFFFF, 0x00080000, 0x000A0000,
               0x01400000, 0x000F0000, 0x80000000, 0xFFFFFFFF, 0x7FFFFFFF]

    for value in special:
        for rd in REGS:
            check_load(rd, value)
            count += 1

    for _ in range(300000):
        value = rng.getrandbits(32)

        if rng.random() < 0.3:
            low, high, _what = rng.choice(bioc.REGIONS)
            value = rng.randrange(low - 4096, high + 4096)

        check_load(rng.choice(REGS), value)
        count += 1

    print("%d constants, all clean and all correct" % count)


if __name__ == "__main__":
    main()
