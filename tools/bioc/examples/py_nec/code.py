# code.py: NEC infrared codes, sent on core 0 and read on core 1, on PB2
# Leave nec_send out when a receiver module is on PB2.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Run python bioc.py code.py, then copy code.py, biocores.py and
# biorun.py to the CIRCUITPY drive.

import biorun

IR_PIN = 2
NO_CODE = 0xFFFFFFFF

LEAD_LOW = 9000
LEAD_HIGH = 4500
SHORT = 562
LONG = 1687


def burst(pin, low_us, high_us):
    drive(pin, 0)
    wait_clocks(us(low_us))

    drive(pin, 1)
    wait_clocks(us(high_us))


def nec_send(pin):
    drive(pin, 1)

    while True:
        code = get()

        burst(pin, LEAD_LOW, LEAD_HIGH)

        for i in range(32):
            if code & 1:
                burst(pin, SHORT, LONG)
            else:
                burst(pin, SHORT, SHORT)

            code >>= 1

        burst(pin, SHORT, SHORT)
        put(1)


def low_us(pin):
    wait_low(pin)
    start = mark()
    wait_high(pin)

    return since(start) // us(1)


def high_us(pin, limit):
    start = mark()

    while sample(pin):
        if since(start) > us(limit):
            return limit

    return since(start) // us(1)


def nec_read(pin):
    release(pin)
    wait_high(pin)

    while True:
        lead = low_us(pin)
        gap = high_us(pin, 6000)

        if lead < 8000 or lead > 10000 or gap < 4000 or gap > 5000:
            put(NO_CODE)
            continue

        code = 0

        for i in range(32):
            low_us(pin)

            if high_us(pin, 3000) > 1125:
                code |= 1 << i

        low_us(pin)
        put(code)


def remote(address, command):
    return address | ((address ^ 0xFF) << 8) | (command << 16) \
        | ((command ^ 0xFF) << 24)


biorun.run(nec_send, 0, IR_PIN)
biorun.run(nec_read, 1, IR_PIN)

codes = (remote(0x00, 0x45), remote(0x10, 0xA2), 0x12345678)
good = 0

for code in codes:
    biorun.put(0, code)

    seen = biorun.get(1)

    biorun.get(0)
    print("0x%08x sent, 0x%08x read" % (code, seen))

    if seen == code:
        good += 1

print("nec: %d of %d" % (good, len(codes)))

biorun.stop_all()
