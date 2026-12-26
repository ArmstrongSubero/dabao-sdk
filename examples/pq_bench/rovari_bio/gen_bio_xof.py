#!/usr/bin/env python3
#
# gen_bio_xof.py: SHAKE squeezing for the BIO cores, writes bio_xof.h and bio_xof.lst
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Job in SRAM, its address comes on the core's own FIFO
#   words 0 to 49   Keccak state, low word first
#   word 50         number of blocks
#   word 51         rate in words, 42 for SHAKE128 and 34 for SHAKE256
#   word 52         output address
#   word 53         set to 1 when done
#
# Pointers are kept two too high so no load offset is 20 modulo 32, a BIO
# core reads those bits as a register and stalls.
#
# Needs the xPack riscv-none-elf tools on the path.

import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
BIOC = os.path.join(SDK, "tools", "bioc")
PREFIX = os.environ.get("CROSS", "riscv-none-elf-")

RC = [
    0x0000000000000001, 0x0000000000008082, 0x800000000000808A, 0x8000000080008000,
    0x000000000000808B, 0x0000000080000001, 0x8000000080008081, 0x8000000000008009,
    0x000000000000008A, 0x0000000000000088, 0x0000000080008009, 0x000000008000000A,
    0x000000008000808B, 0x800000000000008B, 0x8000000000008089, 0x8000000000008003,
    0x8000000000008002, 0x8000000000000080, 0x000000000000800A, 0x800000008000000A,
    0x8000000080008081, 0x8000000000008080, 0x0000000080000001, 0x8000000080008008,
]

# rotation of lane x, y
RHO = [
    [0, 36, 3, 41, 18],
    [1, 44, 10, 45, 2],
    [62, 6, 43, 15, 61],
    [28, 55, 25, 21, 56],
    [27, 20, 39, 8, 14],
]

# memory of one core, 4096 bytes, code from 0
A_AT = 0xD00       # state, 50 words
E_AT = 0xE00       # second state buffer
D_AT = 0xED0       # theta words, 10
V_AT = 0xEF8       # job, blocks left, rate, out, round constant pointer
RC_AT = 0xF20      # 48 words
END_AT = 0xFE0
BIAS = 2

V_JOB, V_LEFT, V_RATE, V_OUT, V_RC = 0, 4, 8, 12, 16

BASE = "x1"
PA = "x2"
PE = "x3"
T1 = "x4"
T2 = "x5"
R = ["x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15"]

out = []


def emit(s):
    out.append("\t" + s)


def label(s):
    out.append(s + ":")


def base(addr):
    return addr - (0x1000 + BIAS)


def lane(x, y):
    # offset of the low word of lane x, y from a biased state pointer
    return 8 * (x + 5 * y) - BIAS


def shl(rd, rs, n):
    if n == 20:
        emit("slli %s, %s, 10" % (rd, rs))
        emit("slli %s, %s, 10" % (rd, rd))
    else:
        emit("slli %s, %s, %d" % (rd, rs, n))


def shr(rd, rs, n):
    if n == 20:
        emit("srli %s, %s, 10" % (rd, rs))
        emit("srli %s, %s, 10" % (rd, rd))
    else:
        emit("srli %s, %s, %d" % (rd, rs, n))


def theta():
    for x in range(5):
        lo, hi = R[2 * x], R[2 * x + 1]
        emit("lw   %s, %d(%s)" % (lo, lane(x, 0), PA))
        emit("lw   %s, %d(%s)" % (hi, lane(x, 0) + 4, PA))
        for y in range(1, 5):
            emit("lw   %s, %d(%s)" % (T1, lane(x, y), PA))
            emit("lw   %s, %d(%s)" % (T2, lane(x, y) + 4, PA))
            emit("xor  %s, %s, %s" % (lo, lo, T1))
            emit("xor  %s, %s, %s" % (hi, hi, T2))
    # D[x] = C[x-1] ^ rotl(C[x+1], 1)
    for x in range(5):
        plo, phi = R[2 * ((x + 4) % 5)], R[2 * ((x + 4) % 5) + 1]
        nlo, nhi = R[2 * ((x + 1) % 5)], R[2 * ((x + 1) % 5) + 1]
        emit("slli %s, %s, 1" % (T1, nlo))
        emit("srli %s, %s, 31" % (T2, nhi))
        emit("or   %s, %s, %s" % (T1, T1, T2))
        emit("xor  %s, %s, %s" % (T1, T1, plo))
        emit("sw   %s, %d(%s)" % (T1, base(D_AT + 8 * x), BASE))
        emit("slli %s, %s, 1" % (T1, nhi))
        emit("srli %s, %s, 31" % (T2, nlo))
        emit("or   %s, %s, %s" % (T1, T1, T2))
        emit("xor  %s, %s, %s" % (T1, T1, phi))
        emit("sw   %s, %d(%s)" % (T1, base(D_AT + 8 * x + 4), BASE))


def row(yy):
    # B[X] = rotl(A[(X + 3 Y) % 5][X] ^ D[...], rho), into the row registers
    for xx in range(5):
        sx, sy = (xx + 3 * yy) % 5, xx
        n = RHO[sx][sy]
        lo, hi = R[2 * xx], R[2 * xx + 1]
        if n >= 32:
            lo, hi = hi, lo
            n -= 32
        # after a rotation by 32 or more the low source word lands in hi
        src_lo, src_hi = (lo, hi)
        emit("lw   %s, %d(%s)" % (src_lo, lane(sx, sy), PA))
        emit("lw   %s, %d(%s)" % (T1, base(D_AT + 8 * sx), BASE))
        emit("lw   %s, %d(%s)" % (src_hi, lane(sx, sy) + 4, PA))
        emit("lw   %s, %d(%s)" % (T2, base(D_AT + 8 * sx + 4), BASE))
        emit("xor  %s, %s, %s" % (src_lo, src_lo, T1))
        emit("xor  %s, %s, %s" % (src_hi, src_hi, T2))
        if n:
            shr(T1, src_lo, 32 - n)
            shr(T2, src_hi, 32 - n)
            shl(src_lo, src_lo, n)
            shl(src_hi, src_hi, n)
            emit("or   %s, %s, %s" % (src_lo, src_lo, T2))
            emit("or   %s, %s, %s" % (src_hi, src_hi, T1))
    # chi, and iota on lane 0
    for xx in range(5):
        for half in range(2):
            b0 = R[2 * xx + half]
            b1 = R[2 * ((xx + 1) % 5) + half]
            b2 = R[2 * ((xx + 2) % 5) + half]
            emit("or   %s, %s, %s" % (T1, b1, b2))
            emit("xor  %s, %s, %s" % (T1, T1, b1))
            emit("xor  %s, %s, %s" % (T1, T1, b0))
            if yy == 0 and xx == 0:
                emit("lw   %s, %d(%s)" % (T2, base(V_AT + V_RC), BASE))
                emit("lw   %s, %d(%s)" % (T2, 4 * half - BIAS, T2))
                emit("xor  %s, %s, %s" % (T1, T1, T2))
            emit("sw   %s, %d(%s)" % (T1, lane(xx, yy) + 4 * half, PE))


def copy_words(tag, src, dst, end):
    label(tag)
    emit("lw   %s, %d(%s)" % (T1, -BIAS, src))
    emit("sw   %s, %d(%s)" % (T1, -BIAS, dst))
    emit("addi %s, %s, 4" % (src, src))
    emit("addi %s, %s, 4" % (dst, dst))
    emit("bne  %s, %s, %s" % (dst, end, tag))


def program():
    out.append(".option norvc")
    out.append(".text")
    label("start")
    emit("lui  %s, 1" % BASE)
    emit("addi %s, %s, %d" % (BASE, BASE, BIAS))

    # the core number is the top two bits of x31
    emit("addi %s, x31, 0" % T1)
    emit("srli %s, %s, 30" % (T1, T1))
    emit("beq  %s, x0, wait0" % T1)
    emit("addi %s, x0, 1" % T2)
    emit("beq  %s, %s, wait1" % (T1, T2))
    emit("addi %s, x0, 2" % T2)
    emit("beq  %s, %s, wait2" % (T1, T2))
    emit("addi x6, x19, %d" % BIAS)
    emit("beq  x0, x0, got")
    label("wait0")
    emit("addi x6, x16, %d" % BIAS)
    emit("beq  x0, x0, got")
    label("wait1")
    emit("addi x6, x17, %d" % BIAS)
    emit("beq  x0, x0, got")
    label("wait2")
    emit("addi x6, x18, %d" % BIAS)

    # x6 is the job, kept, with its three words, then the state comes in
    label("got")
    emit("sw   x6, %d(%s)" % (base(V_AT + V_JOB), BASE))
    emit("lw   %s, %d(x6)" % (T1, 200 - BIAS))
    emit("sw   %s, %d(%s)" % (T1, base(V_AT + V_LEFT), BASE))
    emit("lw   %s, %d(x6)" % (T1, 204 - BIAS))
    emit("slli %s, %s, 2" % (T1, T1))
    emit("sw   %s, %d(%s)" % (T1, base(V_AT + V_RATE), BASE))
    emit("lw   %s, %d(x6)" % (T1, 208 - BIAS))
    emit("addi %s, %s, %d" % (T1, T1, BIAS))
    emit("sw   %s, %d(%s)" % (T1, base(V_AT + V_OUT), BASE))
    emit("addi x7, %s, %d" % (BASE, A_AT - 0x1000))
    emit("addi x8, x7, 200")
    copy_words("copy_in", "x6", "x7", "x8")

    label("block")
    emit("addi %s, %s, %d" % (PA, BASE, A_AT - 0x1000))
    emit("addi %s, %s, %d" % (PE, BASE, E_AT - 0x1000))
    emit("addi %s, %s, %d" % (T1, BASE, RC_AT - 0x1000))
    emit("sw   %s, %d(%s)" % (T1, base(V_AT + V_RC), BASE))

    label("round")
    theta()
    for yy in range(5):
        row(yy)
    emit("addi %s, %s, 0" % (T1, PA))
    emit("addi %s, %s, 0" % (PA, PE))
    emit("addi %s, %s, 0" % (PE, T1))
    emit("lw   %s, %d(%s)" % (T1, base(V_AT + V_RC), BASE))
    emit("addi %s, %s, 8" % (T1, T1))
    emit("sw   %s, %d(%s)" % (T1, base(V_AT + V_RC), BASE))
    emit("addi %s, %s, %d" % (T2, BASE, RC_AT + 192 - 0x1000))
    emit("beq  %s, %s, permuted" % (T1, T2))
    # the round is longer than a branch reaches, so the way back is two hops
    emit("beq  x0, x0, round_far")
    label("permuted")

    # the first rate words of the state go out
    emit("addi x6, %s, %d" % (BASE, A_AT - 0x1000))
    emit("lw   x7, %d(%s)" % (base(V_AT + V_OUT), BASE))
    emit("lw   x8, %d(%s)" % (base(V_AT + V_RATE), BASE))
    emit("add  x8, x8, x7")
    copy_words("copy_out", "x6", "x7", "x8")
    emit("sw   x7, %d(%s)" % (base(V_AT + V_OUT), BASE))
    emit("lw   %s, %d(%s)" % (T1, base(V_AT + V_LEFT), BASE))
    emit("addi %s, %s, -1" % (T1, T1))
    emit("sw   %s, %d(%s)" % (T1, base(V_AT + V_LEFT), BASE))
    emit("beq  %s, x0, done" % T1)
    emit("beq  x0, x0, block_far")

    # the state goes back to the job, then the event bit
    label("done")
    emit("addi x6, %s, %d" % (BASE, A_AT - 0x1000))
    emit("lw   x7, %d(%s)" % (base(V_AT + V_JOB), BASE))
    emit("addi x8, x7, 200")
    copy_words("copy_back", "x6", "x7", "x8")

    # word 53 of the job is set, which tells the CPU this job is done
    emit("addi %s, x0, 1" % T1)
    emit("sw   %s, %d(x7)" % (T1, 12 - BIAS))

    # the core's own copies of the state are cleared before it reports
    emit("addi x6, %s, %d" % (BASE, A_AT - 0x1000))
    emit("addi x7, %s, %d" % (BASE, V_AT - 0x1000))
    label("wipe")
    emit("sw   x0, %d(x6)" % -BIAS)
    emit("addi x6, x6, 4")
    emit("bne  x6, x7, wipe")
    emit("addi %s, x31, 0" % T1)
    emit("srli %s, %s, 30" % (T1, T1))
    emit("addi %s, x0, 1" % T2)
    emit("sll  %s, %s, %s" % (T2, T2, T1))
    emit("addi x28, %s, 0" % T2)
    emit("beq  x0, x0, start_far")

    out.append(".org 0x%X" % RC_AT)
    label("rctab")
    for v in RC:
        out.append("\t.word 0x%08X, 0x%08X" % (v & 0xFFFFFFFF, v >> 32))
    out.append(".org 0x%X" % END_AT)


def hops():
    # a conditional branch reaches 4 KB either way, which covers the whole
    # memory, so the far labels are the near ones
    for i, line in enumerate(out):
        out[i] = (line.replace("round_far", "round")
                  .replace("block_far", "block").replace("start_far", "start"))


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(r.stdout + r.stderr)
    return r.stdout


def main():
    program()
    hops()

    sys.path.insert(0, BIOC)
    import bioc

    tmp = tempfile.mkdtemp(prefix="bioxof_")
    src = os.path.join(tmp, "x.s")
    obj = os.path.join(tmp, "x.o")
    elf = os.path.join(tmp, "x.elf")
    raw = os.path.join(tmp, "x.bin")
    ld = os.path.join(tmp, "x.ld")

    with open(src, "w") as fh:
        fh.write("\n".join(out) + "\n")
    with open(ld, "w") as fh:
        fh.write("SECTIONS { . = 0; .text : { *(.text) } "
                 "/DISCARD/ : { *(.comment) *(.riscv.attributes) } }\n")

    run([PREFIX + "as", "-march=rv32i", "-mabi=ilp32", "-o", obj, src])
    run([PREFIX + "ld", "-m", "elf32lriscv", "-T", ld, "-o", elf, obj])
    run([PREFIX + "objcopy", "-O", "binary", elf, raw])
    dis = run([PREFIX + "objdump", "-d", "-M", "no-aliases,numeric", elf])

    data = open(raw, "rb").read()
    words = [int.from_bytes(data[i:i + 4], "little") for i in range(0, len(data), 4)]

    text = {}
    for line in dis.splitlines():
        parts = line.strip().split("\t")
        if len(parts) >= 3 and parts[0].endswith(":"):
            try:
                a = int(parts[0][:-1], 16)
                w = int(parts[1].strip(), 16)
            except ValueError:
                continue
            if a < A_AT:
                text[a] = (w, (parts[2] + " " + (parts[3] if len(parts) > 3 else "")).strip())

    code_words = max(a for a in text if text[a][0] != 0) // 4 + 1
    if 4 * code_words > A_AT:
        sys.exit("code runs into the data at 0x%X" % A_AT)

    bad = []
    for a in sorted(text):
        w, t = text[a]
        if w == 0:
            continue
        why = bioc.hazards(w, t)
        if why:
            bad.append("0x%03X %08X %s: %s" % (a, w, t, ", ".join(why)))
    for i, w in enumerate(words):
        if bioc.region_of(w):
            bad.append("word 0x%03X 0x%08X looks like a protected address" % (4 * i, w))
    if bad:
        sys.exit("\n".join(bad))

    lines = []
    lines.append("/*")
    lines.append(" * bio_xof.h  SHAKE squeezing on the BIO cores")
    lines.append(" *")
    lines.append(" * Made by gen_bio_xof.py, do not edit by hand. %d instruction words," % code_words)
    lines.append(" * %d words loaded with the round constants, checked with the bioc" % len(words))
    lines.append(" * hazard rules.")
    lines.append(" */")
    lines.append("")
    lines.append("#ifndef ROVARI_BIO_XOF_H")
    lines.append("#define ROVARI_BIO_XOF_H")
    lines.append("")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("#define ROVARI_BIO_XOF_WORDS %du" % len(words))
    lines.append("")
    lines.append("static const uint32_t rovari_bio_xof[%d] = {" % len(words))
    for i in range(0, len(words), 6):
        lines.append("    " + ", ".join("0x%08Xu" % w for w in words[i:i + 6]) + ",")
    lines.append("};")
    lines.append("")
    lines.append("#endif")
    lines.append("")
    with open(os.path.join(HERE, "bio_xof.h"), "w", newline="\n") as fh:
        fh.write("\n".join(lines))
    with open(os.path.join(HERE, "bio_xof.lst"), "w", newline="\n") as fh:
        fh.write(dis)
    print("wrote bio_xof.h,", code_words, "instruction words,", len(words), "words in all")


if __name__ == "__main__":
    main()
