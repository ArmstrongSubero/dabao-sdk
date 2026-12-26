#!/usr/bin/env python3
"""
fleet_bridge_emu.py: the Bao Fleet network bridge, for a board in baoemu

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

  python tools/fleet_bridge_emu.py build/fleet_client.elf --rram board.bin

Type serial, enroll CODE or check. Ctrl+C stops.
The RRAM file keeps the board's key and certificate between runs.
Needs the baoemu shared library (make in baoemu/).
"""

import argparse
import os
import queue
import socket
import sys
import threading

HERE = os.path.dirname(os.path.abspath(__file__))
# baoemu sits beside the SDK, or inside it
sys.path.insert(0, os.path.join(HERE, "..", "..", "baoemu", "python"))
sys.path.insert(0, os.path.join(HERE, "..", "baoemu", "python"))

from baoemu import Bao  # noqa: E402

SYNC = 0xA5


class Bridge:
    def __init__(self, chip, inst=2, echo=True):
        self.chip = chip
        self.inst = inst
        self.echo = echo
        self.sock = None
        self.closed = False
        self.typed = bytearray()
        self.console = bytearray()
        self.rx = bytearray()
        self.frames = 0
        chip.on_uart(self._byte)

    def type(self, text):
        self.typed += text.encode()

    def _byte(self, inst, b):
        if inst != self.inst:
            return
        if not self.rx and b != SYNC:
            self.console.append(b)
            if self.echo:
                sys.stdout.write(chr(b))
                sys.stdout.flush()
            return
        self.rx.append(b)
        if len(self.rx) >= 4:
            n = self.rx[2] | (self.rx[3] << 8)
            if len(self.rx) == 4 + n + 1:
                frame = bytes(self.rx)
                self.rx.clear()
                self._frame(frame)

    def _reply(self, t, payload=b""):
        n = len(payload)
        chk = t ^ (n & 0xFF) ^ (n >> 8)
        for b in payload:
            chk ^= b
        self.chip.uart_send(bytes([SYNC, t, n & 0xFF, n >> 8]) + payload + bytes([chk]), self.inst)

    def _frame(self, f):
        t, n = f[1], f[2] | (f[3] << 8)
        p = f[4:4 + n]
        chk = t ^ f[2] ^ f[3]
        for b in p:
            chk ^= b
        if chk != f[4 + n]:
            sys.stdout.write("\n[bridge] bad checksum on frame 0x%02x\n" % t)
            return
        self.frames += 1
        if t == 0x01:
            host, port = p.decode().rsplit(":", 1)
            self._drop()
            try:
                self.sock = socket.create_connection((host, int(port)), timeout=10)
                self.sock.setblocking(False)
                self.closed = False
                self._reply(0x81, b"\x00")
            except OSError:
                self._reply(0x81, b"\x02")
        elif t == 0x02:
            try:
                self.sock.setblocking(True)
                self.sock.sendall(p)
                self.sock.setblocking(False)
                self._reply(0x82, b"\x00")
            except (OSError, AttributeError):
                self._reply(0x82, b"\x02")
        elif t == 0x03:
            want = p[0] | (p[1] << 8)
            data = b""
            if self.sock and not self.closed:
                try:
                    data = self.sock.recv(want)
                    if data == b"":
                        self.closed = True
                except BlockingIOError:
                    data = b""
                except OSError:
                    self.closed = True
            if data:
                self._reply(0x83, b"\x00" + data)
            elif self.closed or not self.sock:
                self._reply(0x83, b"\x01")
            else:
                self._reply(0x83, b"\x00")
        elif t == 0x04:
            self._drop()
            self._reply(0x84, b"\x00")
        elif t == 0x05:
            data = bytes(self.typed[:64])
            del self.typed[:64]
            self._reply(0x85, data)
        else:
            sys.stdout.write("\n[bridge] unknown frame 0x%02x\n" % t)

    def _drop(self):
        if self.sock:
            try:
                self.sock.close()
            except OSError:
                pass
        self.sock = None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("elf")
    ap.add_argument("--rram", help="RRAM image file, kept between runs")
    args = ap.parse_args()

    chip = Bao()
    chip.set_stop_on_exception(False)
    chip.set_uart_instant(True)
    if args.rram and os.path.exists(args.rram):
        chip.rram_load(args.rram)
    chip.load(args.elf)
    bridge = Bridge(chip)

    lines = queue.Queue()

    def reader():
        for line in sys.stdin:
            lines.put(line)

    threading.Thread(target=reader, daemon=True).start()
    try:
        while True:
            while not lines.empty():
                bridge.type(lines.get())
            stop = chip.run_ms(20)
            if stop not in ("cycle limit", "running"):
                print("\n[bridge] emulator stopped: %s %s" % (stop, chip.stop_message))
                break
    except KeyboardInterrupt:
        pass
    finally:
        if args.rram:
            chip.rram_save(args.rram)


if __name__ == "__main__":
    main()
