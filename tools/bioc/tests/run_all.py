#!/usr/bin/env python3
#
# run_all.py: builds every example and runs it in the Baochip emulator
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Usage: python tests/run_all.py SDK_FOLDER

import glob
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SDK = os.path.abspath(sys.argv[1])

sys.path.insert(0, os.path.join(SDK, "..", "baoemu", "python"))
sys.path.insert(0, os.path.join(SDK, "baoemu", "python"))

from baoemu import Bao

RUNS = (
    ("double", "", 100, "double: 5 of 5"),
    ("traps", "", 400, "traps: 8 of 8, 0 missing"),
    ("traps", "-Os -DTRAPS_RAW", 2500, "traps: 0 of 8, 8 missing"),
    ("square", "", 100, "200000 Hz"),
    ("uart", "", 150, "uart: 23 of 23"),
    ("cores", "", 120, "cores: 10 and 5 edges"),
    ("serial", "", 150, "serial: 23 of 23"),
    ("spi", "", 100, "spi: 6 of 6"),
    ("mixed", "", 100, "mixed: 200 edges in 1 ms"),
    ("servo", "", 200, "servo: 1500 us then 1000 us"),
    ("i2c", "", 30, "i2c: 4 of 4"),
)


def bioc(*args):
    subprocess.check_call([sys.executable, os.path.join(ROOT, "bioc.py")]
                          + list(args))


def build_cores():
    for src in sorted(glob.glob(os.path.join(ROOT, "examples", "*", "bio", "*"))):
        folder = os.path.dirname(os.path.dirname(src))
        host = open(os.path.join(folder, "main.c")).read()

        if "bio_run" in host:
            continue

        if src.endswith((".c", ".s")):
            bioc(src, "-o", folder)

    for src in sorted(glob.glob(os.path.join(ROOT, "examples", "*", "main.c"))):
        if "bio_run" in open(src).read():
            bioc(src)

    traps = os.path.join(ROOT, "examples", "traps")

    bioc(os.path.join(traps, "bio", "traps.c"), "-o", traps, "--raw",
         "-n", "bio_traps_raw")


def build_host(name, options):
    target = os.path.join(SDK, "examples", "bioc_" + name)

    shutil.rmtree(target, ignore_errors=True)
    shutil.copytree(os.path.join(ROOT, "examples", name), target)

    env = dict(os.environ)

    if options:
        env["BAO_OPT"] = options

    if os.name == "nt":
        command = ["cmd", "/c", "bao_flash.bat", "build", "bioc_" + name]
    else:
        command = ["bash", "bao_flash.sh", "build", "bioc_" + name]

    done = subprocess.run(command, cwd=SDK, env=env, capture_output=True,
                          text=True)

    if "BUILD SUCCESS" not in done.stdout:
        sys.exit(done.stdout[-2000:] + done.stderr[-2000:])


WIRES = {"i2c": (("PB2", "PB4"), ("PB3", "PB5"))}


def pulled_low(chip, pin):
    return chip.pin_is_output(pin) and not chip.pin(pin)


def run_wired(chip, wires, ms):
    """Runs in small steps, joining pin pairs like open drain wires."""
    chip.run_ms(1)

    step = max(1, chip.cycles // 4000)
    seen = {}

    while chip.millis < ms:
        before = chip.cycles
        chip.run(step)

        if chip.cycles == before:
            break

        for a, b in wires:
            for near, far in ((a, b), (b, a)):
                level = 0 if pulled_low(chip, far) else 1

                if seen.get(near) != level:
                    seen[near] = level
                    chip.set_input(near, level)


def run_host(name, ms):
    chip = Bao(fast_forward=False)

    chip.set_stop_on_exception(False)
    chip.load(os.path.join(SDK, "build", "bioc_" + name + ".elf"))

    if name in WIRES:
        run_wired(chip, WIRES[name], ms)
    else:
        chip.run_ms(ms)

    return chip.console()


def main():
    passed = 0

    build_cores()

    for name, options, ms, want in RUNS:
        build_host(name, options)

        out = run_host(name, ms)
        ok = want in out
        label = name + (" untouched" if options else "")

        print("%-16s %s  (%s)" % (label, "ok" if ok else "FAILED", want))

        if not ok:
            print(out)

        passed += ok

    print("%d of %d" % (passed, len(RUNS)))
    sys.exit(0 if passed == len(RUNS) else 1)


if __name__ == "__main__":
    main()
