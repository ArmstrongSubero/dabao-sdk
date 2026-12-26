#!/usr/bin/env python3
"""
fleet_emu_test.py: run fleet_client in baoemu against a Bao Fleet server

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

  python tools/fleet_emu_test.py SERVER_FOLDER SIGN_RELEASE_PY

SERVER_FOLDER holds docker-compose.yml, .env and release.key of the running
server. Point fleet_config.h at localhost 8443 and start from release 1.
This deletes the board's record on the server and adds releases 2 and 3.
"""

import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

import fleet_bridge_emu as fb  # noqa: E402
from baoemu import Bao  # noqa: E402

ELF = os.path.join(HERE, "..", "build", "fleet_client.elf")
RRAM = os.path.join(HERE, "..", "build", "fleet_emu_board.bin")
CHECK = r"check (-?\d+): offered (\d+), staged (\d+), heartbeat (-?\d+), ([^\r]*)"
STAGE_BASE = 0x602C0000
STAGED_REC = 0x603C1000

results = []


def note(name, ok, got):
    results.append(bool(ok))
    print("%s  %s   %r" % ("PASS" if ok else "FAIL", name, got), flush=True)


class Server:
    def __init__(self, folder, signer):
        self.folder = folder
        self.signer = signer

    def manage(self, *args):
        return subprocess.check_output(["docker", "compose", "exec", "-T", "web",
                                        "python", "manage.py", *args],
                                       cwd=self.folder).decode()

    def shell(self, code):
        return self.manage("shell", "-c", code)

    def release(self, version, payload_len, damage=False):
        img = os.path.join(self.folder, "test_v%d.baou" % version)
        raw = os.path.join(self.folder, "test_v%d.bin" % version)
        with open(raw, "wb") as f:
            f.write(os.urandom(payload_len))
        subprocess.check_call([sys.executable, self.signer, "sign",
                               os.path.join(self.folder, "release.key"), str(version), raw, img],
                              stdout=subprocess.DEVNULL)
        subprocess.check_call(["docker", "compose", "cp", img, "web:/tmp/test.baou"],
                              cwd=self.folder, stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL)
        self.shell(
            "from fleet.admin import ReleaseForm\n"
            "from fleet.models import Release\n"
            "from django.core.files.uploadedfile import SimpleUploadedFile\n"
            "import hashlib\n"
            "Release.objects.filter(version=%d).delete()\n"
            "f = ReleaseForm(data={'published': True}, files={'image': "
            "SimpleUploadedFile('t.baou', open('/tmp/test.baou', 'rb').read())})\n"
            "assert f.is_valid(), f.errors\n"
            "r = f.save()\n"
            "if %s:\n"
            "    b = bytearray(open(r.image.path, 'rb').read()); b[100] ^= 1\n"
            "    open(r.image.path, 'wb').write(b)\n"
            "    r.sha256 = hashlib.sha256(b).hexdigest(); r.save()\n" % (version, damage))
        with open(img, "rb") as f:
            return f.read()


def boot(fresh=False):
    if fresh and os.path.exists(RRAM):
        os.remove(RRAM)
    chip = Bao()
    chip.set_stop_on_exception(False)
    chip.set_uart_instant(True)
    if os.path.exists(RRAM):
        chip.rram_load(RRAM)
    chip.load(ELF)
    return chip, fb.Bridge(chip, echo=False)


def run_until(chip, br, pattern, host_s=300):
    start = len(br.console)
    t0 = time.time()
    while time.time() - t0 < host_s:
        stop = chip.run_ms(50)
        m = re.search(pattern, br.console.decode(errors="replace")[start:])
        if m:
            return m
        if stop not in ("cycle limit", "running"):
            print("emulator stopped:", stop, chip.stop_message)
            return None
    print("timed out; console tail:", br.console.decode(errors="replace")[-300:])
    return None


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 1
    srv = Server(os.path.abspath(argv[1]), os.path.abspath(argv[2]))
    srv.shell("from fleet.models import Release; Release.objects.all().delete()")
    srv.release(2, 3000)

    chip, br = boot(fresh=True)
    m = run_until(chip, br, r"serial ([0-9a-f]{16}), (not enrolled|enrolled)")
    serial = m.group(1)
    note("board makes its key and serial", m.group(2) == "not enrolled", m.groups())
    srv.shell("from fleet.models import Device; Device.objects.filter(serial='%s').delete()" % serial)
    code = srv.manage("fleet_enroll", serial, "emulated board").strip()

    br.type("enroll WRONG23456\n")
    m = run_until(chip, br, r"enroll (-?\d+): ([^\r]*)")
    note("wrong code refused", m and m.group(1) == "-4" and "wrong code" in m.group(2), m and m.groups())

    br.type("enroll %s\n" % code.lower())
    m = run_until(chip, br, r"enroll (-?\d+): ([^\r]*)")
    note("enrolls with the code", m and m.group(1) == "0", m and m.groups())

    m = run_until(chip, br, CHECK)
    note("first check stages release 2 and sends a heartbeat",
         m and m.groups()[:4] == ("0", "2", "2", "0"), m and m.groups())
    out = srv.shell("from fleet.models import Device; d = Device.objects.get(serial='%s'); "
                    "print(d.status, d.firmware_version, d.last_status)" % serial)
    note("server sees the board", "active 1 ok" in out, out.strip().splitlines()[-1])

    srv.release(3, 5000, damage=True)
    br.type("check\n")
    m = run_until(chip, br, CHECK)
    note("tampered release refused by the signature check",
         m and m.group(1) == "-7" and m.group(3) == "0", m and m.groups())

    good = srv.release(3, 5000)
    br.type("check\n")
    m = run_until(chip, br, CHECK)
    note("good release 3 staged", m and m.groups()[:4] == ("0", "3", "3", "0"), m and m.groups())
    note("staged bytes match the signed release",
         chip.read(STAGE_BASE, len(good)) == good and chip.read(STAGED_REC, 4) == b"BFS1", len(good))
    chip.rram_save(RRAM)

    chip, br = boot()
    m = run_until(chip, br, r"serial ([0-9a-f]{16}), (not enrolled|enrolled)")
    note("after a reboot the same serial, still enrolled",
         m and m.group(1) == serial and m.group(2) == "enrolled", m and m.groups())
    m = run_until(chip, br, CHECK)
    note("after a reboot nothing new to fetch", m and m.groups()[:4] == ("0", "3", "3", "0"),
         m and m.groups())

    srv.shell("from fleet.models import Device; "
              "Device.objects.filter(serial='%s').update(status='revoked')" % serial)
    br.type("check\n")
    m = run_until(chip, br, CHECK)
    note("revoked board refused", m and m.group(1) == "-4" and "revoked" in m.group(5),
         m and m.groups())

    print("\n%d passed, %d failed" % (results.count(True), results.count(False)))
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))
