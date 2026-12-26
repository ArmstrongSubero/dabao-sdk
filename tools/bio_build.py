#!/usr/bin/env python3
#
# bio_build.py: assemble a BIO program and check it for register fields the core misreads
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0

import re
import subprocess
import sys
import tempfile
import os

PREFIX = os.environ.get("CROSS", "riscv-none-elf-")

def main():
    src_path, name = sys.argv[1], sys.argv[2]
    src = open(src_path).read()
    tmp = tempfile.mkdtemp(prefix="bio_")
    s, o = os.path.join(tmp, "p.s"), os.path.join(tmp, "p.o")

    open(s, "w").write(".option norelax\n.text\n" + src + "\n")
    subprocess.check_call([PREFIX + "as", "-march=rv32im", "-mabi=ilp32", "-o", o, s])

    dump = subprocess.check_output(
        [PREFIX + "objdump", "-d", "-M", "no-aliases,numeric", o]).decode()

    rows, bad = [], 0

    for line in dump.splitlines():
        m = re.match(r"\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+(.*)", line)

        if not m:
            continue

        addr, word, text = int(m.group(1), 16), int(m.group(2), 16), m.group(3)
        text = re.sub(r"\s*#.*$", "", text)
        text = re.sub(r"\s+", " ", text.replace("\t", " ")).strip()
        op = word & 0x7F
        f1, f2 = (word >> 15) & 31, (word >> 20) & 31

        named = set(int(r) for r in re.findall(r"\bx(\d+)\b", text.split(" ", 1)[1]
                                               if " " in text else ""))

        why = []

        if f1 == 20 or f2 == 20:
            why.append("quantum halt field")

        if f1 in (16, 17, 18, 19, 30) and f1 not in named:
            why.append("bits 19:15 read x%d" % f1)

        if op in (0x63, 0x23, 0x33) and f2 in (16, 17, 18, 19, 30) and f2 not in named:
            why.append("bits 24:20 read x%d" % f2)

        if why:
            bad += 1

            sys.stderr.write("0x%03X %s: %s\n" % (addr, text, ", ".join(why)))

        rows.append("    0x%08X,  /* %03X: %s */" % (word, addr, text))

    if bad:
        sys.exit("bio_build: %d instruction(s) need moving, add a nop before the target or the jump" % bad)

    print("static const uint32_t %s[] = {" % name)
    print("\n".join(rows))
    print("};")


if __name__ == "__main__":
    main()
