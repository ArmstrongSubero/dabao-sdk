# code.py: 640x480 VGA on three BIO cores, from a 320x240 picture in RRGGBB
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# HSYNC PB4, VSYNC PB5, red PC12 PC11, green PC10 PC9, blue PC8 PC7
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import board
import baobio
import biorun

WIDTH = 320
HEIGHT = 240
TICK_HZ = 12_500_000

HSYNC = 1 << 4
VSYNC = 1 << 5
SYNC_PINS = HSYNC | VSYNC
COLOUR_PINS = 0x3F << 23

LINE_WORDS = WIDTH // 4
LINES = 525
SEEN_LINES = 480
VSYNC_FALL = 490
VSYNC_RISE = 492

frame = biorun.Shared(WIDTH * HEIGHT // 4)


def vga_feed():
    while True:
        row = 0

        for y in range(HEIGHT):
            for twice in range(2):
                for x in range(LINE_WORDS):
                    send(1, frame[row + x])

            row += LINE_WORDS


def vga_pixel():
    pins_mask(COLOUR_PINS)
    pins_write(0)
    pins_output(COLOUR_PINS)
    event_mask(1)

    while True:
        event_read()
        event_clear(1)

        for i in range(LINE_WORDS):
            four = receive(1)

            tick()
            pins_write(four << 23)

            tick()
            pins_write(four << 15)

            tick()
            pins_write(four << 7)

            tick()
            pins_write(four >> 1)

        tick()
        pins_write(0)


def vga_sync(go):
    line = SEEN_LINES
    seen = 0

    pins_mask(SYNC_PINS)
    pins_write(SYNC_PINS)
    pins_output(SYNC_PINS)

    while True:
        tick()
        event_set(seen)

        tick()
        pins_low((line == VSYNC_FALL) << 5)

        tick()
        pins_high((line == VSYNC_RISE) << 5)

        for i in range(326):
            tick()

        tick()
        pins_low(HSYNC)

        for i in range(47):
            tick()

        tick()
        pins_high(HSYNC)

        for i in range(21):
            tick()

        tick()
        line += 1

        if line == LINES:
            line = 0

        seen = line < SEEN_LINES


def box(picture, left, top, wide, high, colour):
    line = bytes([colour]) * wide

    for y in range(top, top + high):
        start = y * WIDTH + left
        picture[start:start + wide] = line


def draw():
    picture = memoryview(frame.memory)

    box(picture, 0, 0, WIDTH, HEIGHT, 0x3F)
    box(picture, 1, 1, WIDTH - 2, HEIGHT - 2, 0x00)

    for bar in range(8):
        red = 0x30 if bar & 4 else 0
        green = 0x0C if bar & 2 else 0
        blue = 0x03 if bar & 1 else 0

        box(picture, 20 + bar * 35, 20, 35, 120, red | green | blue)

    for shade in range(64):
        box(picture, 32 + shade * 4, 160, 4, 60, shade)

    frame.flush()


for pin in (board.PC7, board.PC8, board.PC9, board.PC10, board.PC11,
            board.PC12):
    baobio.strong_drive(pin)

draw()

biorun.pins(SYNC_PINS | COLOUR_PINS)
biorun.snap(1)

biorun.run(vga_feed, 0)
biorun.run_every(vga_pixel, 1, TICK_HZ)
biorun.run_every(vga_sync, 2, TICK_HZ, 1)

print("VGA_UP", WIDTH, HEIGHT)

while True:
    pass
