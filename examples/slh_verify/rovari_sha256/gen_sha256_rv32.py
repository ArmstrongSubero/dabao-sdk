#!/usr/bin/env python3
#
# gen_sha256_rv32.py: write sha256_rv32.h, SHA-256 compression in RV32I assembly
# All rounds are unrolled and interleaved so nothing waits on a shift or load.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0

import os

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

ST = ["s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7"]
MS = ["s8", "s9", "s10", "s11", "a1", "a2", "a3", "a4",
      "a5", "a6", "a7", "t3", "t4", "t5", "t6", "ra"]
KP = "a0"
T = "t0"
U = "t1"
MASK = "t2"

SAVED = ["ra", "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7",
         "s8", "s9", "s10", "s11"]
FRAME = 64
V_SLOT = 52
W_SLOT = 56

out = []


def emit(s):
    out.append(s)


def rev8_pair(r1, r2):
    # byte reverse r1 and r2, MASK holds 0x00FF00FF, the two interleave
    # so no shift result is used by the next instruction
    emit("slli %s, %s, 16" % (T, r1))
    emit("slli %s, %s, 16" % (U, r2))
    emit("srli %s, %s, 16" % (r1, r1))
    emit("srli %s, %s, 16" % (r2, r2))
    emit("or   %s, %s, %s" % (r1, r1, T))
    emit("or   %s, %s, %s" % (r2, r2, U))
    emit("and  %s, %s, %s" % (T, r1, MASK))
    emit("and  %s, %s, %s" % (U, r2, MASK))
    emit("slli %s, %s, 8" % (T, T))
    emit("slli %s, %s, 8" % (U, U))
    emit("srli %s, %s, 8" % (r1, r1))
    emit("srli %s, %s, 8" % (r2, r2))
    emit("and  %s, %s, %s" % (r1, r1, MASK))
    emit("and  %s, %s, %s" % (r2, r2, MASK))
    emit("or   %s, %s, %s" % (r1, r1, T))
    emit("or   %s, %s, %s" % (r2, r2, U))


def round_(a, b, c, d, e, f, g, h, m, k):
    # MASK is free during the rounds and holds K, loaded first so its
    # three slot latency is hidden
    K_ = MASK
    emit("lw   %s, %d(%s)" % (K_, 4 * k, KP))
    # Sigma1(e) = ror 6, 11, 25 as two interleaved chains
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
    emit("add  %s, %s, %s" % (h, h, K_))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("add  %s, %s, %s" % (h, h, m))
    emit("add  %s, %s, %s" % (h, h, T))
    # Ch(e, f, g)
    emit("xor  %s, %s, %s" % (T, f, g))
    emit("and  %s, %s, %s" % (T, T, e))
    emit("xor  %s, %s, %s" % (T, T, g))
    emit("add  %s, %s, %s" % (h, h, T))
    emit("add  %s, %s, %s" % (d, d, h))
    # Sigma0(a) = ror 2, 13, 22, with Maj(a, b, c) filling the gaps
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
    emit("or   %s, %s, %s" % (K_, a, c))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("and  %s, %s, %s" % (K_, K_, b))
    emit("add  %s, %s, %s" % (h, h, T))
    emit("and  %s, %s, %s" % (U, c, a))
    emit("or   %s, %s, %s" % (K_, K_, U))
    emit("add  %s, %s, %s" % (h, h, K_))


def schedule(i):
    # W[i] += W[i+9] + sigma0(W[i+1]) + sigma1(W[i+14]), indices mod 16
    # sigma0 = ror 7, 18, shr 3 and sigma1 = ror 17, 19, shr 10, as
    # interleaved chains so no shift result is used at once
    x0 = MS[i]
    x1 = MS[(i + 1) % 16]
    x9 = MS[(i + 9) % 16]
    xe = MS[(i + 14) % 16]
    T2 = MASK
    emit("srli %s, %s, 11" % (T, x1))
    emit("srli %s, %s, 2" % (T2, xe))
    emit("xor  %s, %s, %s" % (T, T, x1))
    emit("xor  %s, %s, %s" % (T2, T2, xe))
    emit("slli %s, %s, 11" % (U, x1))
    emit("srli %s, %s, 4" % (T, T))
    emit("srli %s, %s, 7" % (T2, T2))
    emit("xor  %s, %s, %s" % (U, U, x1))
    emit("xor  %s, %s, %s" % (T, T, x1))
    emit("xor  %s, %s, %s" % (T2, T2, xe))
    emit("slli %s, %s, 14" % (U, U))
    emit("srli %s, %s, 3" % (T, T))
    emit("srli %s, %s, 10" % (T2, T2))
    emit("xor  %s, %s, %s" % (T, T, U))
    emit("add  %s, %s, %s" % (x0, x0, T))
    # the left half of sigma1 is xe << 15 ^ xe << 13
    emit("slli %s, %s, 15" % (U, xe))
    emit("slli %s, %s, 13" % (T, xe))
    emit("add  %s, %s, %s" % (x0, x0, x9))
    emit("xor  %s, %s, %s" % (T2, T2, U))
    emit("xor  %s, %s, %s" % (T2, T2, T))
    emit("add  %s, %s, %s" % (x0, x0, T2))


def prologue():
    emit("addi sp, sp, -%d" % FRAME)
    for i, r in enumerate(SAVED):
        emit("sw   %s, %d(sp)" % (r, 4 * i))


def epilogue():
    for i, r in enumerate(SAVED):
        emit("lw   %s, %d(sp)" % (r, 4 * i))
    emit("addi sp, sp, %d" % FRAME)
    emit("ret")


def load_block():
    # a0 = v, state and block from memory, byte reversed
    emit("li   %s, 0x00FF00FF" % MASK)
    for i in range(8):
        emit("lw   %s, %d(a0)" % (ST[i], 4 * i))
    for i in range(16):
        emit("lw   %s, %d(a0)" % (MS[i], 32 + 4 * i))
    for i in range(0, 8, 2):
        rev8_pair(ST[i], ST[i + 1])
    for i in range(0, 16, 2):
        rev8_pair(MS[i], MS[i + 1])


def store_result():
    # v from the stack, new state = old state + working state
    emit("lw   a0, %d(sp)" % V_SLOT)
    emit("li   %s, 0x00FF00FF" % MASK)
    for i in range(8):
        emit("lw   %s, %d(a0)" % (MS[i], 4 * i))
    for i in range(0, 8, 2):
        rev8_pair(MS[i], MS[i + 1])
    for i in range(8):
        emit("add  %s, %s, %s" % (ST[i], ST[i], MS[i]))
    for i in range(0, 8, 2):
        rev8_pair(ST[i], ST[i + 1])
    for i in range(8):
        emit("sw   %s, %d(a0)" % (ST[i], 4 * i))


def save_work():
    # the working state and the schedule words to w, kept on the stack
    emit("lw   a0, %d(sp)" % W_SLOT)
    for i in range(8):
        emit("sw   %s, %d(a0)" % (ST[i], 4 * i))
    for i in range(16):
        emit("sw   %s, %d(a0)" % (MS[i], 32 + 4 * i))


def load_work(reg):
    emit("mv   %s, %s" % (T, reg))
    for i in range(8):
        emit("lw   %s, %d(%s)" % (ST[i], 4 * i, T))
    for i in range(16):
        emit("lw   %s, %d(%s)" % (MS[i], 32 + 4 * i, T))


def rounds(blk):
    emit("la   %s, rovari_sha256_rv32_k" % KP)
    names = list(ST)
    for i in range(16):
        a, b, c, d, e, f, g, h = names
        round_(a, b, c, d, e, f, g, h, MS[i], blk * 16 + i)
        names = [h, a, b, c, d, e, f, g]
    # sixteen rounds bring the names back where they started
    assert names == ST


def schedules():
    for i in range(16):
        schedule(i)


def body():
    prologue()
    emit("sw   a0, %d(sp)" % V_SLOT)
    load_block()
    for blk in range(4):
        rounds(blk)
        if blk < 3:
            schedules()
    store_result()
    epilogue()


def body_part(part):
    # part 0 (v, w), parts 1 and 2 (w), part 3 (v, w)
    prologue()
    if part == 0:
        emit("sw   a0, %d(sp)" % V_SLOT)
        emit("sw   a1, %d(sp)" % W_SLOT)
        load_block()
    elif part == 3:
        emit("sw   a0, %d(sp)" % V_SLOT)
        load_work("a1")
    else:
        emit("sw   a0, %d(sp)" % W_SLOT)
        load_work("a0")
    rounds(part)
    if part < 3:
        schedules()
        save_work()
    else:
        store_result()
    epilogue()


PARTS = [
    ("rovari_sha256_rv32_part0", "uint32_t *v, uint32_t *w"),
    ("rovari_sha256_rv32_part1", "uint32_t *w"),
    ("rovari_sha256_rv32_part2", "uint32_t *w"),
    ("rovari_sha256_rv32_part3", "uint32_t *v, const uint32_t *w"),
]


def c_function(lines, name, args, body_lines):
    params = ", ".join("__attribute__((unused)) " + a.strip() for a in args.split(","))
    lines.append("__attribute__((naked, noinline, unused))")
    lines.append("static void %s(%s)" % (name, params))
    lines.append("{")
    lines.append("    __asm__ volatile (")
    for s_ in body_lines:
        lines.append('        "%s\\n"' % s_)
    lines.append("    );")
    lines.append("}")
    lines.append("")


def main():
    global out
    out = []
    body()
    full = out
    parts = []
    for p in range(4):
        out = []
        body_part(p)
        parts.append(out)

    lines = []
    lines.append("/*")
    lines.append(" * sha256_rv32.h  SHA-256 compression in RV32I assembly")
    lines.append(" *")
    lines.append(" * Made by gen_sha256_rv32.py, do not edit by hand.")
    lines.append(" * rovari_sha256_compress_rv32 is %d instructions, all rounds unrolled." % len(full))
    lines.append(" * The four part functions do the same compression in four pieces")
    lines.append(" * (%s instructions), keeping the working" % ", ".join(str(len(x)) for x in parts))
    lines.append(" * state and the schedule words in w[0..23] between them, so other")
    lines.append(" * work can run in between. Part 0 reads v, part 3 writes v[0..7].")
    lines.append(" */")
    lines.append("")
    lines.append("#ifndef ROVARI_SHA256_RV32_H")
    lines.append("#define ROVARI_SHA256_RV32_H")
    lines.append("")
    lines.append("#include <stdint.h>")
    lines.append("")
    lines.append("__attribute__((used))")
    lines.append("static const uint32_t rovari_sha256_rv32_k[64] = {")
    for i in range(0, 64, 4):
        lines.append("    " + ", ".join("0x%08Xu" % x for x in K[i:i + 4]) + ",")
    lines.append("};")
    lines.append("")
    c_function(lines, "rovari_sha256_compress_rv32", "uint32_t *v", full)
    for (name, args), body_lines in zip(PARTS, parts):
        c_function(lines, name, args, body_lines)
    lines.append("#endif")
    lines.append("")
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sha256_rv32.h")
    with open(path, "w", newline="\n") as fh:
        fh.write("\n".join(lines))
    print("wrote", path, len(full), "instructions,", [len(x) for x in parts])


if __name__ == "__main__":
    main()
