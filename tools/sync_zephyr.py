#!/usr/bin/env python3
"""
sync_zephyr.py: keep the SDK drivers in the Zephyr port the same as the SDK

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage:
  python sync_zephyr.py <Dabao-Zephyr folder>           list what differs
  python sync_zephyr.py <Dabao-Zephyr folder> --copy    copy the SDK files over

Exit status is 1 when something differs and --copy was not given.
"""

import filecmp
import os
import shutil
import sys

SDK = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DRIVERS = os.path.join(SDK, "src", "bao1x")
REGS = os.path.join(DRIVERS, "hardware_regs", "include", "hardware", "regs")
BASE = os.path.join(SDK, "src", "common", "bao_base", "include", "bao")
UDC = os.path.join(SDK, "third_party", "tinyusb", "src", "portable", "corigine", "udc")


def pairs(port):
    hal = os.path.join(port, "hal", "sdk")
    for folder, _, files in os.walk(hal):
        for name in files:
            there = os.path.join(folder, name)
            yield os.path.join(DRIVERS, os.path.relpath(there, hal)), there

    include = os.path.join(port, "hal", "include")
    for name in ("addressmap.h", "iox.h", "pmu.h", "sce.h", "timer.h", "udma.h"):
        yield os.path.join(REGS, name), os.path.join(include, "hardware", "regs", name)
    for name in ("bao_forbidden.h", "platform.h"):
        yield os.path.join(BASE, name), os.path.join(include, "bao", name)

    for name in ("dcd_corigine_udc.c", "dcd_corigine_udc.h", "udc_regs.h"):
        yield os.path.join(UDC, name), os.path.join(port, "drivers", "usb", "udc", "corigine", name)


def main():
    args = [a for a in sys.argv[1:] if a != "--copy"]
    copy = "--copy" in sys.argv[1:]

    if len(args) != 1 or not os.path.isdir(os.path.join(args[0], "hal", "sdk")):
        sys.exit("usage: python sync_zephyr.py <Dabao-Zephyr folder> [--copy]")

    total = 0
    changed = 0

    for ours, theirs in sorted(pairs(args[0])):
        total += 1
        name = os.path.relpath(theirs, args[0])

        if not os.path.exists(ours):
            print("not in the SDK  " + name)
            changed += 1
        elif not os.path.exists(theirs) or not filecmp.cmp(ours, theirs, shallow=False):
            print(("copied  " if copy else "differs  ") + name)
            changed += 1
            if copy:
                shutil.copyfile(ours, theirs)

    print("%d files, %d %s" % (total, changed, "copied" if copy else "different"))
    sys.exit(1 if changed and not copy else 0)


if __name__ == "__main__":
    main()
