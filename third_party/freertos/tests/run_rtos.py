"""
run_rtos.py: build the FreeRTOS examples and run them on baoemu

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage:
  python3 third_party/freertos/tests/run_rtos.py [-Og] [-Os] [-O2] [--soak SECONDS] [name ...]

The default is -Og and -Os with a 10 second soak.
rtos_runaway is also built with RUNAWAY_DEEP. Never flash those builds,
the script deletes them.
"""

import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
# baoemu sits beside the SDK, or inside it
for place in (os.path.dirname(SDK), SDK):
    sys.path.insert(0, os.path.join(place, "baoemu", "python"))
if "BAOEMU_PY" in os.environ:
    sys.path.insert(0, os.environ["BAOEMU_PY"])
from baoemu import Bao  # noqa: E402

PASS = "RESULT PASS"

# name, emulated ms, line that must appear
EXAMPLES = [
    ("rtos_hello", 2500, PASS),
    ("rtos_queue", 2000, PASS),
    ("rtos_sync", 3000, PASS),
    ("rtos_timing", 5500, PASS),
    ("rtos_sched", 2500, PASS),
    ("rtos_heap", 1500, PASS),
    ("rtos_notify", 2500, PASS),
    ("rtos_fromisr", 3000, PASS),
    ("rtos_isr", 2500, PASS),
    ("rtos_delay", 3000, PASS),
    ("rtos_static", 2500, PASS),
    ("rtos_qset", 2500, PASS),
    ("rtos_stats", 2500, PASS),
    ("rtos_hooks", 2500, PASS),
    ("rtos_drivers", 3000, PASS),
    ("rtos_usb_cdc", 0, "USB: configured by the host, high speed"),
    ("rtos_tickless", 0, PASS),
    ("rtos_wfidiag", 1000, PASS),
    ("rtos_overflow", 1500, "STACK OVERFLOW in task greedy"),
    ("rtos_runaway", 500, "*** STACK OVERFLOW *** sp=61000040"),
    ("rtos_soak", 0, PASS),
    ("rtos_suite", 60000, "SUITE: 16 tests, 0 failed"),
]


def text(chip):
    out = chip.console()
    return out.decode("latin-1") if isinstance(out, bytes) else out


def run_tickless(chip):
    chip.set_input("PB4", 1)
    for _ in range(300):
        chip.run_ms(10)
        if "waiting for 40 falling edges" in text(chip):
            break
    chip.run_ms(20)
    for _ in range(40):
        chip.set_input("PB4", 0)
        chip.run_ms(25)
        chip.set_input("PB4", 1)
        chip.run_ms(25)
    chip.run_ms(300)


def run_usb(chip):
    """Push 4000 bytes through the echo in mixed chunk sizes. True when they all come back."""
    chip.run_ms(800)
    data = bytes((i * 7 + 13) % 251 for i in range(4000))
    sizes = [1, 5, 64, 63, 65, 200, 512, 17, 300]
    pos = k = 0
    while pos < len(data):
        n = sizes[k % len(sizes)]
        k += 1
        chip.usb_serial_send(data[pos:pos + n])
        pos += n
        chip.run_ms(20)
    chip.run_ms(1500)
    return bytes(chip.usb_text) == data


def run_runaway(opt, soak):
    """The three endless recursion builds. Returns an error text, or None."""
    for words in (4, 64, 1024):
        flags = "%s -DRUNAWAY_DEEP=1 -DRUNAWAY_FRAME_WORDS=%d" % (opt, words)
        try:
            ok, out = run("rtos_runaway", 500, "*** STACK OVERFLOW ***", flags, soak, deep=True)
        finally:
            for ext in (".elf", ".bin", ".uf2"):
                path = os.path.join(SDK, "build", "rtos_runaway" + ext)
                if os.path.exists(path):
                    os.remove(path)
        if not ok:
            return "endless recursion, %d word frames\n%s" % (words, out)
    return None


def run(example, ms, expect, opt, soak, deep=False):
    if example == "rtos_runaway" and not deep:
        error = run_runaway(opt, soak)
        if error:
            return False, error
    flags = opt + (" -DSOAK_SECONDS=%d" % soak if example == "rtos_soak" else "")
    env = dict(os.environ, BAO_OPT=flags)
    if example == "rtos_suite":
        subprocess.run([sys.executable, os.path.join(HERE, "make_suite.py")], check=True, capture_output=True)
    built = subprocess.run(["bash", os.path.join(SDK, "bao_flash.sh"), "build", example],
                           env=env, capture_output=True, text=True)
    log = built.stdout + built.stderr
    if built.returncode != 0 or "BUILD SUCCESS" not in log:
        return False, "build failed\n" + log[-3000:]
    if "warning" in log:
        return False, "build warnings\n" + log[-3000:]
    chip = Bao()
    chip.set_stop_on_exception(False)
    chip.load(os.path.join(SDK, "build", example + ".elf"))
    if example == "rtos_drivers":
        chip.attach("mpu6050", 0, 0x68)
        chip.attach("spi-loopback", 2)
    usb_ok = True
    if example == "rtos_usb_cdc":
        usb_ok = run_usb(chip)
    elif example == "rtos_tickless":
        run_tickless(chip)
    elif example == "rtos_soak":
        chip.run_ms(soak * 1000 + 1500)
    else:
        chip.run_ms(ms)
    out = text(chip)
    if chip.stop_reason == "guard":
        return False, out + "\n" + chip.stop_message
    bad = any(word in out for word in ("FAIL", "TRAP", "ASSERT"))
    if example == "rtos_suite":
        bad = bad or out.count("RESULT PASS") != 16
    if example == "rtos_usb_cdc":
        bad = bad or not usb_ok or "echoed" not in out
    if example == "rtos_drivers":
        whole = re.findall(r"^talker [AB] line \d\d abcdefghijklmnopqrstuvwxyz\r?$", out, re.M)
        bad = bad or len(whole) != 100 or out.count("talker") != 100
    return (expect in out) and not bad, out


def main():
    args = sys.argv[1:]
    soak = 10
    if "--soak" in args:
        i = args.index("--soak")
        soak = int(args[i + 1])
        del args[i:i + 2]
    opts = [a for a in args if a.startswith("-O")] or ["-Og", "-Os"]
    names = [a for a in args if not a.startswith("-")]
    chosen = [e for e in EXAMPLES if not names or e[0] in names]
    failed = 0
    for opt in opts:
        for example, ms, expect in chosen:
            ok, out = run(example, ms, expect, opt, soak)
            print("%s  %-14s %s" % ("PASS" if ok else "FAIL", example, opt), flush=True)
            if not ok:
                failed += 1
                print(out)
    total = len(opts) * len(chosen)
    print("%d of %d passed" % (total - failed, total))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
