#!/usr/bin/env python3
"""
gen_keccak_rv32.py: write keccak_rv32.h, Keccak-f[1600] in RV32IM assembly
Round formulas and offsets come from XKCP's KeccakP-1600-64.macros.

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage, from this folder
  python3 gen_keccak_rv32.py path/to/XKCP/lib/low/KeccakP-1600/common/KeccakP-1600-64.macros
"""

import os
import re
import sys

COLS = "aeiou"
ROWS = "bgkms"
COMPLEMENTED = ["be", "bi", "go", "ki", "mi", "sa"]

RC = [
    0x0000000000000001, 0x0000000000008082, 0x800000000000808A, 0x8000000080008000,
    0x000000000000808B, 0x0000000080000001, 0x8000000080008081, 0x8000000000008009,
    0x000000000000008A, 0x0000000000000088, 0x0000000080008009, 0x000000008000000A,
    0x000000008000808B, 0x800000000000008B, 0x8000000000008089, 0x8000000000008003,
    0x8000000000008002, 0x8000000000000080, 0x000000000000800A, 0x800000008000000A,
    0x8000000080008081, 0x8000000000008080, 0x0000000080000001, 0x8000000080008008,
]


def lane(name):
    return 5 * ROWS.index(name[0]) + COLS.index(name[1])


def parse(path):
    text = open(path).read()
    start = text.index("#ifdef UseBebigokimisa")
    body = text[start:text.index("#else /* UseBebigokimisa */", start)]
    body = body[body.index("#define thetaRhoPiChiIotaPrepareTheta"):]
    body = body[:body.index("\n\n")]

    groups = []
    cur = None
    loads = {}
    for raw in body.split("\\\n"):
        s = raw.strip()
        m = re.match(r"B(\w\w) = (?:ROL64\(A##(\w\w), (\d+)\)|A##(\w\w));", s)
        if m:
            b = m.group(1)
            src = m.group(2) or m.group(4)
            rot = int(m.group(3)) if m.group(3) else 0
            if b[1] == "a":
                cur = {"b": [], "out": []}
                groups.append(cur)
            cur["b"].append((b, src, rot))
            continue
        m = re.match(r"A##(\w\w) \^= D(\w);", s)
        if m:
            loads[m.group(1)] = m.group(2)
            continue
        m = re.match(r"E##(\w\w) = *(\(~)?B(\w\w)\)? *\^ *\( *(\(~)?B(\w\w)\)? *([|&]) *(\(~)?B(\w\w)\)? *\);", s)
        if m:
            cur["out"].append({
                "e": m.group(1),
                "p": m.group(3), "pn": bool(m.group(2)),
                "q": m.group(5), "qn": bool(m.group(4)),
                "op": m.group(6),
                "r": m.group(8), "rn": bool(m.group(7)),
            })
    assert len(groups) == 5
    for g in groups:
        assert len(g["b"]) == 5 and len(g["out"]) == 5
        for b, src, rot in g["b"]:
            g.setdefault("d", {})[b] = loads[src]
    return groups


class Gen:
    def __init__(self):
        self.lines = []

    def op(self, s):
        self.lines.append(s)


D_REGS = ["s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9"]
B_REGS = ["s10", "s11", "a3", "a4", "a5", "a6", "a7", "t3", "t4", "t5"]
T = ["t0", "t1", "t2", "t6"]
SRC_PTR = {"A": "a0", "E": "sp"}


def emit_round(g, groups, src, dst):
    sp = SRC_PTR[src]
    dp = SRC_PTR[dst]

    # theta, column parities into the B registers, lo then hi
    for x in range(5):
        for half in range(2):
            c = B_REGS[2 * x + half]
            g.op("lw %s, %d(%s)" % (c, 8 * x + 4 * half, sp))
            for y in range(1, 5, 2):
                g.op("lw %s, %d(%s)" % (T[0], 8 * (5 * y + x) + 4 * half, sp))
                g.op("lw %s, %d(%s)" % (T[1], 8 * (5 * (y + 1) + x) + 4 * half, sp))
                g.op("xor %s, %s, %s" % (c, c, T[0]))
                g.op("xor %s, %s, %s" % (c, c, T[1]))

    # D[x] = C[x-1] ^ rol(C[x+1], 1)
    for x in range(5):
        pl, ph = B_REGS[2 * ((x - 1) % 5)], B_REGS[2 * ((x - 1) % 5) + 1]
        nl, nh = B_REGS[2 * ((x + 1) % 5)], B_REGS[2 * ((x + 1) % 5) + 1]
        dl, dh = D_REGS[2 * x], D_REGS[2 * x + 1]
        g.op("srli %s, %s, 31" % (T[0], nh))
        g.op("slli %s, %s, 1" % (T[1], nl))
        g.op("srli %s, %s, 31" % (T[2], nl))
        g.op("slli %s, %s, 1" % (T[3], nh))
        g.op("or %s, %s, %s" % (T[1], T[1], T[0]))
        g.op("or %s, %s, %s" % (T[3], T[3], T[2]))
        g.op("xor %s, %s, %s" % (dl, pl, T[1]))
        g.op("xor %s, %s, %s" % (dh, ph, T[3]))

    dmap = {c: (D_REGS[2 * i], D_REGS[2 * i + 1]) for i, c in enumerate(COLS)}

    for grp in groups:
        regs = {}
        for i, (b, s_lane, rot) in enumerate(grp["b"]):
            lo, hi = B_REGS[2 * i], B_REGS[2 * i + 1]
            off = 8 * lane(s_lane)
            g.op("lw %s, %d(%s)" % (lo, off, sp))
            g.op("lw %s, %d(%s)" % (hi, off + 4, sp))
            regs[b] = [lo, hi, rot]
        for b, s_lane, rot in grp["b"]:
            lo, hi, _ = regs[b]
            dl, dh = dmap[grp["d"][b]]
            g.op("xor %s, %s, %s" % (lo, lo, dl))
            g.op("xor %s, %s, %s" % (hi, hi, dh))
        for b, s_lane, rot in grp["b"]:
            lo, hi, _ = regs[b]
            if rot == 0:
                continue
            if rot == 32:
                regs[b][0], regs[b][1] = hi, lo
                continue
            n = rot if rot < 32 else rot - 32
            g.op("srli %s, %s, %d" % (T[0], hi, 32 - n))
            g.op("srli %s, %s, %d" % (T[1], lo, 32 - n))
            g.op("slli %s, %s, %d" % (lo, lo, n))
            g.op("slli %s, %s, %d" % (hi, hi, n))
            g.op("or %s, %s, %s" % (lo, lo, T[0]))
            g.op("or %s, %s, %s" % (hi, hi, T[1]))
            if rot > 32:
                regs[b][0], regs[b][1] = hi, lo
        for o in grp["out"]:
            off = 8 * lane(o["e"])
            for half in range(2):
                p = regs["" + o["p"]][half]
                q = regs[o["q"]][half]
                r = regs[o["r"]][half]
                if o["qn"]:
                    g.op("not %s, %s" % (T[0], q))
                    q = T[0]
                if o["rn"]:
                    g.op("not %s, %s" % (T[1], r))
                    r = T[1]
                g.op("%s %s, %s, %s" % ("or" if o["op"] == "|" else "and", T[2], q, r))
                if o["pn"]:
                    g.op("not %s, %s" % (T[3], p))
                    p = T[3]
                g.op("xor %s, %s, %s" % (T[2], T[2], p))
                if o["e"] == "ba":
                    g.op("lw %s, %d(a1)" % (T[0], 4 * half))
                    g.op("xor %s, %s, %s" % (T[2], T[2], T[0]))
                g.op("sw %s, %d(%s)" % (T[2], off + 4 * half, dp))
    g.op("addi a1, a1, 8")


def complement(g):
    for n in COMPLEMENTED:
        off = 8 * lane(n)
        for half in range(2):
            g.op("lw t0, %d(a0)" % (off + 4 * half))
            g.op("not t0, t0")
            g.op("sw t0, %d(a0)" % (off + 4 * half))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    groups = parse(sys.argv[1])

    g = Gen()
    saved = ["s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11"]
    g.op("addi sp, sp, -256")
    for i, r in enumerate(saved):
        g.op("sw %s, %d(sp)" % (r, 200 + 4 * i))
    complement(g)
    g.op("la a1, rovari_keccak_rv32_rc")
    g.op("addi a2, a1, 192")
    g.op("1:")
    emit_round(g, groups, "A", "E")
    emit_round(g, groups, "E", "A")
    g.op("bne a1, a2, 1b")
    complement(g)
    for i, r in enumerate(saved):
        g.op("lw %s, %d(sp)" % (r, 200 + 4 * i))
    g.op("addi sp, sp, 256")
    g.op("ret")

    out = []
    out.append("/*")
    out.append(" * keccak_rv32.h  Keccak-f[1600] in RV32IM assembly, made by gen_keccak_rv32.py, do not edit")
    out.append(" *")
    out.append(" * Copyright (c) 2026 Armstrong Subero")
    out.append(" * SPDX-License-Identifier: Apache-2.0")
    out.append(" *")
    out.append(" * The round structure, chi formulas and rotation offsets come from")
    out.append(" * XKCP's KeccakP-1600-64.macros (CC0) with lane complementing. State is")
    out.append(" * 25 little endian 64 bit lanes, as mlkem-native and mldsa-native keep it.")
    out.append(" * %d instructions in the loop body, two rounds per pass." % sum(1 for l in g.lines[g.lines.index("1:") + 1:] if not l.endswith(":") and not l.startswith("bne")))
    out.append(" */")
    out.append("")
    out.append("#ifndef ROVARI_KECCAK_RV32_H")
    out.append("#define ROVARI_KECCAK_RV32_H")
    out.append("")
    out.append("#include <stdint.h>")
    out.append("")
    out.append("__attribute__((used, aligned(8)))")
    out.append("const uint32_t rovari_keccak_rv32_rc[48] = {")
    for v in RC:
        out.append("    0x%08xu, 0x%08xu," % (v & 0xFFFFFFFF, v >> 32))
    out.append("};")
    out.append("")
    out.append("__attribute__((naked, noinline, used))")
    out.append("static void rovari_keccakf1600_rv32(__attribute__((unused)) uint64_t *state)")
    out.append("{")
    out.append("    __asm__ volatile (")
    for l in g.lines:
        out.append('        "%s\\n"' % l)
    out.append("    );")
    out.append("}")
    out.append("")
    out.append("#endif")
    out.append("")
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "keccak_rv32.h"), "w", newline="\n") as f:
        f.write("\n".join(out))
    print("wrote keccak_rv32.h, %d lines of assembly" % len(g.lines))


if __name__ == "__main__":
    main()
