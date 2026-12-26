#!/usr/bin/env python3
#
# gen_bio_wots.py: WOTS+ chains for the BIO cores, writes bio_wots.h and bio_wots.lst
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Job in SRAM, 32 words, its address comes on the core's own FIFO
#   0 to 7    PK.seed state
#   8 to 23   first block of the chain
#   24        number of compressions
#   25        hash address of the first block
#   26 to 29  chain end, written back
#
# No offset, constant or shift is 20 modulo 32, a BIO core reads those bits
# as a register and stalls.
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

K = [
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
]

# memory of one core, 4096 bytes, code from 0
IV_AT = 0x7E0     # 8 words, the PK.seed state
W_AT = 0x800      # 64 words of schedule, W[0..15] is the block
K_AT = 0x900      # 64 words of K
END_AT = 0xA00

assert IV_AT + 32 == W_AT and W_AT + 256 == K_AT and K_AT + 256 == END_AT

ST = ["x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15"]
T = "x5"
U = "x6"
P = "x7"
END = "x1"
JOB = "x3"
STEPS = "x4"
ADDR = "x2"

out = []


def emit(s):
    out.append("\t" + s)


def label(s):
    out.append(s + ":")


def li(rd, v):
    # constants below 4096, as one addi or as lui 1 and a negative addi
    assert 0 <= v < 4096 and (v & 31) != 20
    if v < 2048:
        emit("addi %s, x0, %d" % (rd, v))
    else:
        emit("lui  %s, 1" % rd)
        emit("addi %s, %s, %d" % (rd, rd, v - 4096))


def round_(a, b, c, d, e, f, g, h, off):
    emit("lw   %s, %d(%s)" % (T, off, P))
    emit("lw   %s, %d(%s)" % (U, off + 256, P))
    emit("add  %s, %s, %s" % (h, h, T))
    emit("add  %s, %s, %s" % (h, h, U))
    # Sigma1(e) = ror 6, 11, 25
    emit("srli %s, %s, 14" % (T, e))
    emit("slli %s, %s, 5" % (U, e))
    emit("xor  %s, %s, %s" % (T, T, e))
    emit("xor  %s, %s, %s" % (U, U, e))
    emit("srli %s, %s, 5" % (T, T))
    emit("slli %s, %s, 14" % (U, U))
    emit("xor  %s, %s, %s" % (T, T, e))
    emit("xor  %s, %s, %s" % (U, U, e))
    emit("srli %s, %s, 6" % (T, T))
    emit("slli %s, %s, 7" % (U, U))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("add  %s, %s, %s" % (h, h, T))
    # Ch(e, f, g)
    emit("xor  %s, %s, %s" % (T, f, g))
    emit("and  %s, %s, %s" % (T, T, e))
    emit("xor  %s, %s, %s" % (T, T, g))
    emit("add  %s, %s, %s" % (h, h, T))
    emit("add  %s, %s, %s" % (d, d, h))
    # Sigma0(a) = ror 2, 13, 22
    emit("srli %s, %s, 9" % (T, a))
    emit("slli %s, %s, 11" % (U, a))
    emit("xor  %s, %s, %s" % (T, T, a))
    emit("xor  %s, %s, %s" % (U, U, a))
    emit("srli %s, %s, 11" % (T, T))
    emit("slli %s, %s, 9" % (U, U))
    emit("xor  %s, %s, %s" % (T, T, a))
    emit("xor  %s, %s, %s" % (U, U, a))
    emit("srli %s, %s, 2" % (T, T))
    emit("slli %s, %s, 10" % (U, U))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("add  %s, %s, %s" % (h, h, T))
    # Maj(a, b, c)
    emit("or   %s, %s, %s" % (T, a, c))
    emit("and  %s, %s, %s" % (T, T, b))
    emit("and  %s, %s, %s" % (U, c, a))
    emit("or   %s, %s, %s" % (T, T, U))
    emit("add  %s, %s, %s" % (h, h, T))


def program():
    out.append(".option norvc")
    out.append(".text")
    label("start")
    # the core number is the top two bits of x31
    emit("addi %s, x31, 0" % T)
    emit("srli %s, %s, 30" % (T, T))
    emit("beq  %s, x0, wait0" % T)
    li(U, 1)
    emit("beq  %s, %s, wait1" % (T, U))
    li(U, 2)
    emit("beq  %s, %s, wait2" % (T, U))
    emit("addi %s, x19, 0" % JOB)
    emit("beq  x0, x0, got")
    label("wait0")
    emit("addi %s, x16, 0" % JOB)
    emit("beq  x0, x0, got")
    label("wait1")
    emit("addi %s, x17, 0" % JOB)
    emit("beq  x0, x0, got")
    label("wait2")
    emit("addi %s, x18, 0" % JOB)

    # the PK.seed state and the block, 24 words, into IV and W[0..15]
    label("got")
    emit("addi %s, %s, 0" % (T, JOB))
    li(U, IV_AT)
    li(END, W_AT + 64)
    label("copy")
    emit("lw   %s, 0(%s)" % (P, T))
    emit("sw   %s, 0(%s)" % (P, U))
    emit("addi %s, %s, 4" % (T, T))
    emit("addi %s, %s, 4" % (U, U))
    emit("bne  %s, %s, copy" % (U, END))
    emit("lw   %s, 96(%s)" % (STEPS, JOB))
    emit("lw   %s, 100(%s)" % (ADDR, JOB))

    label("step")
    # schedule, W[t] = W[t-16] + s0(W[t-15]) + W[t-7] + s1(W[t-2])
    li(P, W_AT + 64)
    li(END, W_AT + 256)
    label("sched")
    x1, xe, r, v = "x8", "x9", "x10", "x11"
    emit("lw   %s, -60(%s)" % (x1, P))
    emit("lw   %s, -8(%s)" % (xe, P))
    emit("lw   %s, -64(%s)" % (r, P))
    emit("lw   %s, -28(%s)" % (v, P))
    emit("add  %s, %s, %s" % (r, r, v))
    # s0 = ror 7, ror 18, shr 3
    emit("srli %s, %s, 11" % (T, x1))
    emit("slli %s, %s, 11" % (U, x1))
    emit("xor  %s, %s, %s" % (T, T, x1))
    emit("xor  %s, %s, %s" % (U, U, x1))
    emit("srli %s, %s, 4" % (T, T))
    emit("slli %s, %s, 14" % (U, U))
    emit("xor  %s, %s, %s" % (T, T, x1))
    emit("srli %s, %s, 3" % (T, T))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("add  %s, %s, %s" % (r, r, T))
    # s1 = ror 17, ror 19, shr 10
    emit("srli %s, %s, 2" % (T, xe))
    emit("xor  %s, %s, %s" % (T, T, xe))
    emit("srli %s, %s, 7" % (T, T))
    emit("xor  %s, %s, %s" % (T, T, xe))
    emit("srli %s, %s, 10" % (T, T))
    emit("slli %s, %s, 15" % (U, xe))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("slli %s, %s, 13" % (U, xe))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("add  %s, %s, %s" % (r, r, T))
    emit("sw   %s, 0(%s)" % (r, P))
    emit("addi %s, %s, 4" % (P, P))
    emit("bne  %s, %s, sched" % (P, END))

    # working state from the PK.seed state
    li(P, IV_AT)
    for i in range(5):
        emit("lw   %s, %d(%s)" % (ST[i], 4 * i, P))
    emit("addi %s, %s, 16" % (P, P))
    for i in range(5, 8):
        emit("lw   %s, %d(%s)" % (ST[i], 4 * (i - 4), P))

    # 64 rounds, eight to a pass, W at P and K at P + 256
    li(P, W_AT)
    li(END, W_AT + 256)
    label("rounds")
    names = list(ST)
    for r_ in range(8):
        a, b, c, d, e, f, g, h = names
        round_(a, b, c, d, e, f, g, h, 4 * (r_ & 3))
        names = [h, a, b, c, d, e, f, g]
        if r_ & 3 == 3:
            emit("addi %s, %s, 16" % (P, P))
    assert names == ST
    emit("bne  %s, %s, rounds" % (P, END))

    # the first four words of the new state are the chain value
    li(P, IV_AT)
    for i in range(4):
        emit("lw   %s, %d(%s)" % (T, 4 * i, P))
        emit("add  %s, %s, %s" % (ST[i], ST[i], T))

    emit("addi %s, %s, -1" % (STEPS, STEPS))
    emit("beq  %s, x0, done" % STEPS)

    # next block, W[5..9] from the chain value and the next hash address,
    # with P at W[6]
    emit("addi %s, %s, 1" % (ADDR, ADDR))
    li(P, W_AT + 24)
    s0, s1, s2, s3 = ST[0:4]
    emit("slli %s, %s, 16" % (T, ADDR))
    emit("srli %s, %s, 16" % (U, s0))
    emit("or   %s, %s, %s" % (T, T, U))
    emit("sw   %s, -4(%s)" % (T, P))
    emit("slli %s, %s, 16" % (T, s0))
    emit("srli %s, %s, 16" % (U, s1))
    emit("or   %s, %s, %s" % (T, T, U))
    emit("sw   %s, 0(%s)" % (T, P))
    emit("slli %s, %s, 16" % (T, s1))
    emit("srli %s, %s, 16" % (U, s2))
    emit("or   %s, %s, %s" % (T, T, U))
    emit("sw   %s, 4(%s)" % (T, P))
    emit("slli %s, %s, 16" % (T, s2))
    emit("srli %s, %s, 16" % (U, s3))
    emit("or   %s, %s, %s" % (T, T, U))
    emit("sw   %s, 8(%s)" % (T, P))
    emit("lw   %s, 12(%s)" % (U, P))
    emit("slli %s, %s, 16" % (U, U))
    emit("srli %s, %s, 16" % (U, U))
    emit("slli %s, %s, 16" % (T, s3))
    emit("or   %s, %s, %s" % (T, T, U))
    emit("sw   %s, 12(%s)" % (T, P))
    emit("beq  x0, x0, step")

    # the chain end back to the job, then the event bit
    label("done")
    for i in range(4):
        emit("sw   %s, %d(%s)" % (ST[i], 104 + 4 * i, JOB))
    emit("addi %s, x31, 0" % T)
    emit("srli %s, %s, 30" % (T, T))
    li(U, 1)
    emit("sll  %s, %s, %s" % (U, U, T))
    emit("addi x28, %s, 0" % U)
    emit("beq  x0, x0, start")

    out.append(".org 0x%X" % K_AT)
    label("ktab")
    for v in K:
        out.append("\t.word 0x%08X" % v)
    out.append(".org 0x%X" % END_AT)
    label("image_end")


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(r.stdout + r.stderr)
    return r.stdout


def main():
    program()

    sys.path.insert(0, BIOC)
    import bioc

    tmp = tempfile.mkdtemp(prefix="biowots_")
    src = os.path.join(tmp, "w.s")
    obj = os.path.join(tmp, "w.o")
    elf = os.path.join(tmp, "w.elf")
    raw = os.path.join(tmp, "w.bin")
    ld = os.path.join(tmp, "w.ld")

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
            if a < IV_AT:
                text[a] = (w, (parts[2] + " " + (parts[3] if len(parts) > 3 else "")).strip())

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

    code_words = max(a for a in text if text[a][0] != 0) // 4 + 1
    if 4 * code_words > IV_AT:
        sys.exit("code runs into the data at 0x%X" % IV_AT)
    lines = []
    lines.append("/*")
    lines.append(" * bio_wots.h  WOTS+ chains on the BIO cores")
    lines.append(" *")
    lines.append(" * Made by gen_bio_wots.py, do not edit by hand. %d instruction words," % code_words)
    lines.append(" * %d words loaded with the K table, checked with the bioc hazard rules." % len(words))
    lines.append(" */")
    lines.append("")
    lines.append("#ifndef ROVARI_BIO_WOTS_H")
    lines.append("#define ROVARI_BIO_WOTS_H")
    lines.append("")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("#define ROVARI_BIO_WOTS_WORDS %du" % len(words))
    lines.append("")
    lines.append("static const uint32_t rovari_bio_wots[%d] = {" % len(words))
    for i in range(0, len(words), 6):
        lines.append("    " + ", ".join("0x%08Xu" % w for w in words[i:i + 6]) + ",")
    lines.append("};")
    lines.append("")
    lines.append("#endif")
    lines.append("")
    with open(os.path.join(HERE, "bio_wots.h"), "w", newline="\n") as fh:
        fh.write("\n".join(lines))
    with open(os.path.join(HERE, "bio_wots.lst"), "w", newline="\n") as fh:
        fh.write(dis)
    print("wrote bio_wots.h,", code_words, "instruction words,", len(words), "words in all")


if __name__ == "__main__":
    main()
