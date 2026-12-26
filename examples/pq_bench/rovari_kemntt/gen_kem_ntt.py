#!/usr/bin/env python3
"""
gen_kem_ntt.py: write kem_ntt_rv32.h, the ML-KEM NTT and inverse NTT in RV32IM assembly
Follows the C in mlkem/src/poly.c and gives the same coefficients.

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage, from this folder
  python3 gen_kem_ntt.py
"""

import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))


def fqmul(dst, src, zeta, tmp):
    return [
        "mul %s, %s, %s" % (dst, src, zeta),
        "mul %s, %s, t5" % (tmp, dst),
        "slli %s, %s, 16" % (tmp, tmp),
        "srai %s, %s, 16" % (tmp, tmp),
        "mul %s, %s, t6" % (tmp, tmp),
        "sub %s, %s, %s" % (dst, dst, tmp),
        "srai %s, %s, 16" % (dst, dst),
    ]


def barrett(dst, src, tmp):
    return [
        "mul %s, %s, t4" % (tmp, src),
        "srai %s, %s, 25" % (tmp, tmp),
        "addi %s, %s, 1" % (tmp, tmp),
        "srai %s, %s, 1" % (tmp, tmp),
        "mul %s, %s, t6" % (tmp, tmp),
        "sub %s, %s, %s" % (dst, src, tmp),
    ]


def fwd_bfly(x, y, zeta, ta, tb):
    """After this x holds r[j] and tb holds r[j + len]."""
    return fqmul(y, y, zeta, ta) + [
        "sub %s, %s, %s" % (tb, x, y),
        "add %s, %s, %s" % (x, x, y),
    ]


def inv_bfly(x, y, zeta, ta, tb):
    """After this x holds r[j] and y holds r[j + len]."""
    return [
        "add %s, %s, %s" % (tb, x, y),
        "sub %s, %s, %s" % (y, y, x),
    ] + barrett(x, tb, ta) + fqmul(y, y, zeta, ta)


def interleave(a, b):
    out = []
    for i in range(max(len(a), len(b))):
        if i < len(a):
            out.append(a[i])
        if i < len(b):
            out.append(b[i])
    return out


SAVE = ["addi sp, sp, -16", "sw s0, 0(sp)", "sw s1, 4(sp)", "sw s2, 8(sp)", "sw s3, 12(sp)"]
RESTORE = ["lw s0, 0(sp)", "lw s1, 4(sp)", "lw s2, 8(sp)", "lw s3, 12(sp)", "addi sp, sp, 16", "ret"]


def forward():
    g = list(SAVE)
    g += ["li t6, 3329", "li t5, 62209", "addi a0, a0, 512",
          "la a1, rovari_kem_zetas + 2", "li a2, 256"]


    # layers 1 to 7, half block 128 down to 2 coefficients, zetas 1 to 127
    g += ["1:", "addi a3, a0, -512"]
    g += ["2:", "lh a5, 0(a1)", "addi a1, a1, 2",
          "mv a6, a3", "add a7, a3, a2", "mv a4, a7"]
    g += ["3:", "lh t0, 0(a6)", "lh t1, 0(a7)", "lh s0, 2(a6)", "lh s1, 2(a7)"]
    g += interleave(fwd_bfly("t0", "t1", "a5", "t2", "t3"),
                    fwd_bfly("s0", "s1", "a5", "s2", "s3"))
    g += ["sh t0, 0(a6)", "sh t3, 0(a7)", "sh s0, 2(a6)", "sh s3, 2(a7)",
          "addi a6, a6, 4", "addi a7, a7, 4", "bne a6, a4, 3b"]
    g += ["mv a3, a7", "bne a3, a0, 2b"]
    g += ["srli a2, a2, 1", "li t0, 4", "bgeu a2, t0, 1b"]
    return g + RESTORE


def inverse():
    g = list(SAVE)
    g += ["li t6, 3329", "li t5, 62209", "li t4, 20159", "addi a0, a0, 512"]

    # scale by 1441, the Montgomery factor and the NTT twist
    g += ["li a5, 1441", "addi a6, a0, -512"]
    g += ["1:", "lh t0, 0(a6)", "lh s0, 2(a6)"]
    g += interleave(fqmul("t0", "t0", "a5", "t2"), fqmul("s0", "s0", "a5", "s2"))
    g += ["sh t0, 0(a6)", "sh s0, 2(a6)", "addi a6, a6, 4", "bne a6, a0, 1b"]

    g += ["la a1, rovari_kem_zetas + 254"]

    # layers 7 to 1, half block 2 up to 128 coefficients, zetas 127 down to 1
    g += ["li a2, 4"]
    g += ["3:", "addi a3, a0, -512"]
    g += ["4:", "lh a5, 0(a1)", "addi a1, a1, -2",
          "mv a6, a3", "add a7, a3, a2", "mv a4, a7"]
    g += ["5:", "lh t0, 0(a6)", "lh t1, 0(a7)", "lh s0, 2(a6)", "lh s1, 2(a7)"]
    g += interleave(inv_bfly("t0", "t1", "a5", "t2", "t3"),
                    inv_bfly("s0", "s1", "a5", "s2", "s3"))
    g += ["sh t0, 0(a6)", "sh t1, 0(a7)", "sh s0, 2(a6)", "sh s1, 2(a7)",
          "addi a6, a6, 4", "addi a7, a7, 4", "bne a6, a4, 5b"]
    g += ["mv a3, a7", "bne a3, a0, 4b"]
    g += ["slli a2, a2, 1", "li t0, 512", "bltu a2, t0, 3b"]
    return g + RESTORE


def function(name, lines):
    out = ["__attribute__((naked, noinline, used))",
           "static void %s(__attribute__((unused)) int16_t *r)" % name,
           "{",
           "    __asm__ volatile ("]
    for l in lines:
        out.append('        "%s\\n"' % l)
    out += ["    );", "}", ""]
    return out


def main():
    text = open(os.path.join(HERE, "..", "mlkem", "src", "zetas.inc")).read()
    body = text[text.index("mlk_zetas[128] = {") + len("mlk_zetas[128] = {"):]
    body = body[:body.index("}")]
    zetas = [int(v) for v in re.findall(r"-?\d+", body)]
    assert len(zetas) == 128

    out = [
        "/*",
        " * kem_ntt_rv32.h  ML-KEM NTT and inverse NTT in RV32IM assembly, made by gen_kem_ntt.py, do not edit",
        " *",
        " * Copyright (c) 2026 Armstrong Subero",
        " * SPDX-License-Identifier: Apache-2.0",
        " *",
        " * Same steps and results as mlk_poly_ntt_c and mlk_poly_invntt_tomont_c",
        " * in mlkem-native. Zetas from mlkem/src/zetas.inc.",
        " */",
        "",
        "#ifndef ROVARI_KEM_NTT_RV32_H",
        "#define ROVARI_KEM_NTT_RV32_H",
        "",
        "#include <stdint.h>",
        "",
        "__attribute__((used, aligned(4)))",
        "const int16_t rovari_kem_zetas[128] = {",
    ]
    for i in range(0, 128, 12):
        out.append("    " + ", ".join("%d" % z for z in zetas[i:i + 12]) + ",")
    out += ["};", ""]
    out += function("rovari_kem_ntt_rv32", forward())
    out += function("rovari_kem_invntt_rv32", inverse())
    out += ["#endif", ""]
    with open(os.path.join(HERE, "kem_ntt_rv32.h"), "w", newline="\n") as f:
        f.write("\n".join(out))
    print("wrote kem_ntt_rv32.h, %d and %d lines of assembly" % (len(forward()), len(inverse())))


if __name__ == "__main__":
    main()
