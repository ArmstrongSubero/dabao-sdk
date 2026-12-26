#!/usr/bin/env python3
#
# fuzz_protocols.py: random traffic through the protocol examples, under CircuitPython in
# the emulator
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Usage: python tests/fuzz_protocols.py SDK_FOLDER FIRMWARE_ELF [seeds] [names]
#
# Set BAOEMU_PY to use an emulator outside the SDK folder.

import ast
import ctypes
import os
import random
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SDK = os.path.abspath(sys.argv[1])
ELF = os.path.abspath(sys.argv[2])
SEEDS = int(sys.argv[3]) if len(sys.argv) > 3 else 2
NAMES = sys.argv[4].split(",") if len(sys.argv) > 4 else None

sys.path.insert(0, os.path.join(SDK, "..", "baoemu", "python"))
sys.path.insert(0, os.environ.get("BAOEMU_PY",
                                  os.path.join(SDK, "baoemu", "python")))

import baoemu

from baoemu import Bao

HEAD = '''
import random

random.seed(SEED)


def take(core, wait=0.5):
    end = time.monotonic() + wait

    while not biorun.has(core):
        if time.monotonic() > end:
            return -1

    return biorun.get(core)

'''

UART = '''
good = 0
total = 0

for baud in (19200, 115200, 460800, 1000000):
    biorun.run_every(uart_tx, 0, baud, UART_PIN)
    biorun.run(uart_rx, 1, UART_PIN, biorun.FCLK_HZ // baud)
    time.sleep(0.01)

    for n in range(40):
        value = random.getrandbits(8)
        biorun.put(0, value)
        total += 1
        good += take(1) == value

print("FUZZ uart", good, total)
'''

SPI = '''
good = 0
total = 0

for mode in range(4):
    for hz in (100000, 500000, 1000000):
        biorun.run_every(spi, 0, 2 * hz, SCK_PIN, MOSI_PIN, MISO_PIN, mode)
        biorun.run(spi_listen, 1, SCK_PIN, MOSI_PIN, mode)

        for n in range(12):
            value = random.getrandbits(8)
            biorun.put(0, value)
            total += 1
            good += take(0) == value and take(1) == value

print("FUZZ spi", good, total)
'''

I2C = '''
model = [0x11, 0x22, 0x33, 0x44]
good = 0
total = 0

biorun.run_every(i2c, 0, 4 * BUS_HZ, SDA_PIN, SCL_PIN)
biorun.run(i2c_device, 1, DEV_SDA, DEV_SCL)
time.sleep(0.01)

for n in range(40):
    pick = random.randrange(5)
    reg = random.randrange(4)
    total += 1

    if pick < 2:
        value = random.getrandbits(8)
        biorun.put(0, (DEVICE << 16) | (reg << 8) | value)
        good += take(0) == 0
        model[reg] = value
    elif pick < 4:
        biorun.put(0, READ | (DEVICE << 16) | (reg << 8))
        good += take(0) == model[reg]
    else:
        other = random.randrange(8, 0x78)

        if other == DEVICE:
            other += 1

        biorun.put(0, (other << 16) | (reg << 8))
        good += take(0) == NACK

print("FUZZ i2c", good, total)
'''

ONEWIRE = '''
def job(word):
    biorun.put(0, word)

    return take(0)


good = 0
total = 0

biorun.run(onewire, 0, BUS_PIN)
biorun.run(ow_device, 1, DEV_PIN)
time.sleep(0.01)

for n in range(8):
    values = [random.getrandbits(8) for i in range(4)]
    total += 3

    good += job(RESET) == 1
    job(WRITE | KEEP)

    for value in values:
        job(WRITE | value)

    job(RESET)
    job(WRITE | GIVE)
    good += [job(READ) for i in range(4)] == values

    job(RESET)
    job(WRITE | READ_NUMBER)
    good += tuple(job(READ) for i in range(8)) == NUMBER

print("FUZZ onewire", good, total)
'''

WS2812 = '''
good = 0
total = 0

biorun.run(ws2812, 0, LED_PIN)
biorun.run(ws_listen, 1, LED_PIN)

for n in range(12):
    colours = [random.getrandbits(24) for i in range(random.randrange(1, 9))]

    for led, colour in enumerate(colours):
        pixels[led] = colour

    biorun.put(0, len(colours))

    for colour in colours:
        total += 1
        good += take(1) == colour

    take(0)

print("FUZZ ws2812", good, total)
'''

NEC = '''
good = 0
total = 0

biorun.run(nec_send, 0, IR_PIN)
biorun.run(nec_read, 1, IR_PIN)

for n in range(5):
    code = random.getrandbits(32)
    biorun.put(0, code)
    total += 1
    good += take(1, 1.0) == code
    take(0, 1.0)

print("FUZZ nec", good, total)
'''

QUAD = '''
good = 0
total = 0
expect = 0

biorun.run(quad_turn, 0, A_PIN, B_PIN)
biorun.run(quad_count, 1, A_PIN, B_PIN)

for n in range(14):
    steps = random.randrange(-300, 301)
    turn(steps)
    expect += steps
    total += 1
    good += position() == expect

print("FUZZ quad", good, total)
'''

SERVO = '''
good = 0
total = 0

shared[WIDTH] = 1500
biorun.run(servo, 0, SERVO_PIN)
biorun.run(measure, 1, SERVO_PIN)

for n in range(6):
    width_us = random.randrange(500, 2501)
    shared[WIDTH] = width_us
    seen = settle()
    total += 1
    good += width_us - 2 <= seen <= width_us + 2

print("FUZZ servo", good, total)
'''

PS2 = '''
biorun.run(keyboard, 0, CLOCK_PIN, DATA_PIN)

print("type on")

codes = []

while len(codes) < WANT:
    frame = take(0, 2.0)

    if frame < 0:
        break

    if good(frame):
        codes.append("%02X" % ((frame >> 1) & 0xFF))

print("CODES", " ".join(codes))
'''

VGA = '''
def lcg(x):
    return (x * 1103515245 + 12345) & 0x7FFFFFFF


x = SEED
base = []

for i in range(WIDTH):
    x = lcg(x)
    base.append((x >> 16) & 0x3F)

picture = memoryview(frame.memory)

for y in range(HEIGHT):
    k = (y * 7) % WIDTH
    picture[y * WIDTH:(y + 1) * WIDTH] = bytes(base[k:] + base[:k])

frame.flush()

biorun.pins(SYNC_PINS | COLOUR_PINS)
biorun.snap(1)
biorun.run(vga_feed, 0)
biorun.run_every(vga_pixel, 1, TICK_HZ)
biorun.run_every(vga_sync, 2, TICK_HZ, 1)

print("VGA_UP")

while True:
    pass
'''

KEYS = {
    "a": 0x1C, "b": 0x32, "c": 0x21, "d": 0x23, "e": 0x24, "f": 0x2B,
    "g": 0x34, "h": 0x33, "i": 0x43, "j": 0x3B, "k": 0x42, "l": 0x4B,
    "m": 0x3A, "n": 0x31, "o": 0x44, "p": 0x4D, "q": 0x15, "r": 0x2D,
    "s": 0x1B, "t": 0x2C, "u": 0x3C, "v": 0x2A, "w": 0x1D, "x": 0x22,
    "y": 0x35, "z": 0x1A, "0": 0x45, "1": 0x16, "2": 0x1E, "3": 0x26,
    "4": 0x25, "5": 0x2E, "6": 0x36, "7": 0x3D, "8": 0x3E, "9": 0x46,
}

# name: (example, main program, pin pairs joined like wires, ms allowed)
CASES = {
    "uart": ("py_serial", UART, (), 20000),
    "spi": ("py_spi", SPI, (), 20000),
    "i2c": ("py_i2c", I2C, (("PB2", "PB4"), ("PB3", "PB5")), 20000),
    "onewire": ("py_onewire", ONEWIRE, (("PB2", "PB4"),), 30000),
    "ws2812": ("py_ws2812", WS2812, (), 20000),
    "nec": ("py_nec", NEC, (), 20000),
    "quad": ("py_quad", QUAD, (), 20000),
    "servo": ("py_servo", SERVO, (), 20000),
    "ps2": ("py_ps2", PS2, (), 20000),
    "vga": ("py_vga", VGA, (), 20000),
}

FILES = ("biorun.py", "biocores.py", "code.py")
VGA_PINS = "hs=PB4,vs=PB5,r=PC12+PC11,g=PC10+PC9,b=PC8+PC7"
LEVELS = (0, 85, 170, 255)


def setting(node, known):
    """Whether a line at the top sets a number, a table or shared memory."""
    calls = [n for n in ast.walk(node.value) if isinstance(n, ast.Call)]
    names = [n.id for n in ast.walk(node.value) if isinstance(n, ast.Name)]

    return all(isinstance(c.func, ast.Attribute) and c.func.attr == "Shared"
               for c in calls) and all(n in known for n in names)


def program(example, body, seed, extra=""):
    """The example's imports, numbers and functions with a new main."""
    path = os.path.join(ROOT, "examples", example, "code.py")
    source = open(path).read()
    lines = source.split("\n")
    keep = []

    known = {"biorun"}

    for node in ast.parse(source).body:
        if isinstance(node, ast.Assign):
            if not setting(node, known):
                continue

            known.update(t.id for t in node.targets
                         if isinstance(t, ast.Name))

        if isinstance(node, (ast.Import, ast.ImportFrom, ast.Assign,
                             ast.FunctionDef)):
            keep.append("\n".join(lines[node.lineno - 1:node.end_lineno]))

            if isinstance(node, ast.FunctionDef):
                keep.append("")

    text = "\n".join(keep)

    if "import time" not in text:
        text = "import time\n" + text

    return "%s\n\nSEED = %d\n%s%s%s" % (text, seed, extra, HEAD, body)


def run_ms(b, ms):
    for _ in range(ms):
        b.run_ms(1)


def output(b):
    out = b.usb_serial()

    return out[out.rfind("soft reboot"):]


def wait_for(b, text, ms):
    for i in range(ms):
        b.run_ms(1)

        if i % 50 == 0 and (text in output(b) or "Traceback" in output(b)):
            break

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


def vga_check(b, seed):
    lib = baoemu._lib
    lib.bao_vga_rgb.argtypes = [ctypes.c_void_p, ctypes.c_char_p,
                                ctypes.POINTER(ctypes.c_uint32)]
    rgb = ctypes.create_string_buffer(640 * 480 * 3)
    frames = ctypes.c_uint32()

    lib.bao_vga_rgb(b._h, rgb, ctypes.byref(frames))

    data = rgb.raw
    x = seed
    base = []

    for i in range(320):
        x = (x * 1103515245 + 12345) & 0x7FFFFFFF
        base.append((x >> 16) & 0x3F)

    good = 0

    for row in range(480):
        k = ((row // 2) * 7) % 320
        line = base[k:] + base[:k]
        want = b"".join(bytes((LEVELS[c >> 4], LEVELS[(c >> 2) & 3],
                               LEVELS[c & 3])) * 2 for c in line)

        good += data[row * 1920:(row + 1) * 1920] == want

    return good, 480


def run_case(name, seed):
    example, body, wires, ms = CASES[name]
    folder = tempfile.mkdtemp(prefix="bioc_proto_")
    extra = ""
    typed = ""

    if name == "ps2":
        rng = random.Random(seed)
        typed = "".join(rng.choice(sorted(KEYS)) for _ in range(12))
        extra = "WANT = %d\n" % (3 * len(typed))

    with open(os.path.join(folder, "code.py"), "w") as f:
        f.write(program(example, body, seed, extra))

    subprocess.check_output([sys.executable, os.path.join(ROOT, "bioc.py"),
                             os.path.join(folder, "code.py")])

    b = Bao()

    if name == "vga":
        b.attach("vga", 0, 0, VGA_PINS)

    if name == "ps2":
        b.attach("ps2kbd", 0, 0, "clk=PB2,dat=PB3")

    if wires:
        join(b, wires)

    b.load(ELF)
    run_ms(b, 3000)
    b.usb_serial_send(b"\r\n")
    run_ms(b, 300)

    for item in FILES:
        b.usb_disk_put(item, open(os.path.join(folder, item)).read())
        run_ms(b, 1000)

    b.usb_serial_send(b"\x04")

    if name == "vga":
        if not wait_for(b, "VGA_UP", ms):
            print(output(b)[-400:])

            return 0, 480

        run_ms(b, 120)

        return vga_check(b, seed)

    if name == "ps2":
        wait_for(b, "type on", ms)
        run_ms(b, 300)
        baoemu._lib.bao_ps2_type.argtypes = [ctypes.c_void_p,
                                             ctypes.c_char_p]
        baoemu._lib.bao_ps2_type(b._h, typed.encode())
        wait_for(b, "CODES", ms)

        m = re.search(r"CODES ?([0-9A-F ]*)", output(b))
        got = m.group(1).split() if m else []
        want = []

        for ch in typed:
            want += ["%02X" % KEYS[ch], "F0", "%02X" % KEYS[ch]]

        return sum(a == c for a, c in zip(got, want)), len(want)

    wait_for(b, "FUZZ " + name, ms)

    m = re.search(r"FUZZ %s (\d+) (\d+)" % name, output(b))

    if not m:
        print(output(b)[-600:])

        return 0, 1

    return int(m.group(1)), int(m.group(2))


def main():
    bad = 0

    for name in NAMES or list(CASES):
        for seed in range(1, SEEDS + 1):
            good, total = run_case(name, seed)
            bad += good != total
            print("%s seed %d: %d of %d" % (name, seed, good, total))
            sys.stdout.flush()

    print("protocol fuzz: %s" % ("all the same" if not bad
                                 else "%d runs differ" % bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
