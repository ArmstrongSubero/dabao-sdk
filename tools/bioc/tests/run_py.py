#!/usr/bin/env python3
#
# run_py.py: build the CircuitPython examples and run them in the emulator
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Usage: python tests/run_py.py SDK_FOLDER FIRMWARE_ELF
#
# Set BAOEMU_PY to use an emulator outside the SDK folder.

import ctypes
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SDK = os.path.abspath(sys.argv[1])
ELF = os.path.abspath(sys.argv[2])

sys.path.insert(0, os.path.join(SDK, "..", "baoemu", "python"))
sys.path.insert(0, os.environ.get("BAOEMU_PY",
                                  os.path.join(SDK, "baoemu", "python")))

import baoemu

from baoemu import Bao

RUNS = (
    ("py_serial", "serial: 28 of 28"),
    ("py_spi", "spi: 24 of 24"),
    ("py_i2c", "i2c: 4 of 4"),
    ("py_onewire", "onewire: 3 of 3"),
    ("py_ws2812", "ws2812: 8 of 8"),
    ("py_nec", "nec: 3 of 3"),
    ("py_quad", "quad: 5 of 5"),
    ("py_cores", "cores: 10 and 5 edges"),
    ("py_servo", "servo: 1500 us then 1000 us"),
    ("py_ps2", "ps2: 1C F0 1C 32 F0 32"),
    ("py_vga", "VGA_UP 320 240"),
    ("py_cfile", "spi: 6 of 6"),
)

# Pin pairs joined the way wires with a pull up would join them.
WIRES = {
    "py_i2c": (("PB2", "PB4"), ("PB3", "PB5")),
    "py_onewire": (("PB2", "PB4"),),
}

FILES = ("biorun.py", "biocores.py", "code.py")
VGA_PINS = "hs=PB4,vs=PB5,r=PC12+PC11,g=PC10+PC9,b=PC8+PC7"
WHITE = b"\xff\xff\xff"


def run_ms(b, ms):
    for _ in range(ms):
        b.run_ms(1)


def output(b):
    out = b.usb_serial()

    return out[out.rfind("soft reboot"):]


def wait_for(b, text, ms):
    for i in range(ms):
        b.run_ms(1)

        if i % 50 == 0 and text in output(b):
            return True

    return text in output(b)


def join(b, wires):
    def on_gpio(port, out, oe):
        if port != 1:
            return

        for near, far in wires:
            x, y = int(near[2:]), int(far[2:])
            low = ((oe >> x) & 1 and not (out >> x) & 1) \
                or ((oe >> y) & 1 and not (out >> y) & 1)

            b.set_input(near, 0 if low else 1)
            b.set_input(far, 0 if low else 1)

    b.on_gpio(on_gpio)

    for near, far in wires:
        b.set_input(near, 1)
        b.set_input(far, 1)


def vga_ok(b):
    lib = baoemu._lib
    lib.bao_vga_rgb.argtypes = [ctypes.c_void_p, ctypes.c_char_p,
                                ctypes.POINTER(ctypes.c_uint32)]
    lib.bao_vga_report.argtypes = [ctypes.c_void_p, ctypes.c_char_p,
                                   ctypes.c_int]
    rgb = ctypes.create_string_buffer(640 * 480 * 3)
    frames = ctypes.c_uint32()
    report = ctypes.create_string_buffer(2000)

    lib.bao_vga_rgb(b._h, rgb, ctypes.byref(frames))
    lib.bao_vga_report(b._h, report, 2000)

    text = report.value.decode()
    data = rgb.raw

    def pixel(x, y):
        at = (y * 640 + x) * 3

        return data[at:at + 3]

    border = all(pixel(x, y) == WHITE
                 for x in (0, 1, 638, 639) for y in range(480)) \
        and all(pixel(x, y) == WHITE
                for y in (0, 1, 478, 479) for x in range(640))
    inside = pixel(2, 2) != WHITE and pixel(637, 477) != WHITE
    timing = "line 31.250 kHz (32.000 to 32.000 us)" in text \
        and "525 to 525 lines" in text \
        and "hsync low 3.840 to 3.840 us" in text

    print(text.strip())

    return border and inside and timing


def run_one(name, want):
    folder = os.path.join(ROOT, "examples", name)

    subprocess.check_call([sys.executable, os.path.join(ROOT, "bioc.py"),
                           os.path.join(folder, "code.py")])

    b = Bao()

    if name == "py_vga":
        b.attach("vga", 0, 0, VGA_PINS)

    if name == "py_ps2":
        b.attach("ps2kbd", 0, 0, "clk=PB2,dat=PB3")

    if name in WIRES:
        join(b, WIRES[name])

    b.load(ELF)
    run_ms(b, 3000)
    b.usb_serial_send(b"\r\n")
    run_ms(b, 300)

    for item in FILES:
        b.usb_disk_put(item, open(os.path.join(folder, item)).read())
        run_ms(b, 1000)

    b.usb_serial_send(b"\x04")

    if name == "py_ps2":
        wait_for(b, "type on", 6000)
        run_ms(b, 300)
        baoemu._lib.bao_ps2_type.argtypes = [ctypes.c_void_p,
                                             ctypes.c_char_p]
        baoemu._lib.bao_ps2_type(b._h, b"ab")

    ok = wait_for(b, want, 16000)

    if ok and name == "py_vga":
        run_ms(b, 200)
        ok = vga_ok(b)

    return ok


def main():
    good = 0

    for name, want in RUNS:
        ok = run_one(name, want)
        good += ok
        print("%s: %s (%s)" % (name, "pass" if ok else "FAIL", want))

    print("%d of %d" % (good, len(RUNS)))
    sys.exit(0 if good == len(RUNS) else 1)


if __name__ == "__main__":
    main()
