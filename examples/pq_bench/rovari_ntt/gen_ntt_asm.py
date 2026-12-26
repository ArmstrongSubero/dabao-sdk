#!/usr/bin/env python3
"""
gen_ntt_asm.py: write mldsa_rv32im_asm.inc, mldsa-native's RV32IM NTT as one asm block
The instructions are upstream's. Run it again after updating mldsa.

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage, from this folder
  python3 gen_ntt_asm.py [path to riscv-none-elf-gcc]
"""

import os
import subprocess
import sys


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    gcc = sys.argv[1] if len(sys.argv) > 1 else "riscv-none-elf-gcc"
    src = os.path.join(here, "..", "mldsa", "mldsa_native_asm.S")
    text = subprocess.check_output([
        gcc, "-march=rv32imac_zicsr_zifencei", "-mabi=ilp32", "-E", "-P",
        "-DROVARI_PQ_NTT_ASM", src], text=True)

    lines = []
    for raw in text.splitlines():
        s = raw.strip()
        if not s or s.startswith(".section .note.GNU-stack"):
            continue
        lines.append(s)
    if not any("rovari_mldsa65_ntt_rv32im_fastmul_asm" in l for l in lines):
        sys.exit("the NTT symbol is missing, check the config and compiler")

    # A program that builds all three parameter sets has the prefix
    # rovari_mldsa for this shared code, so each routine gets that name too.
    for sym in ("intt_rv32im_fastmul_asm", "ntt_rv32im_fastmul_asm",
                "poly_pointwise_montgomery_rv32im_asm"):
        lines.append(".global rovari_mldsa_%s" % sym)
        lines.append(".set rovari_mldsa_%s, rovari_mldsa65_%s" % (sym, sym))

    out = [
        "/*",
        " * mldsa_rv32im_asm.inc  made by gen_ntt_asm.py, do not edit",
        " *",
        " * mldsa-native's RV32IM NTT assembly, preprocessed for this config.",
        " * Copyright (c) The mlkem-native project authors",
        " * Copyright (c) The mldsa-native project authors",
        " * SPDX-License-Identifier: Apache-2.0 OR ISC OR MIT",
        " */",
        "",
        "__asm__(",
        '    ".pushsection .text\\n"',
        '    ".option push\\n"',
    ]
    for l in lines:
        out.append('    "%s\\n"' % l.replace("\\", "\\\\").replace('"', '\\"'))
    out += [
        '    ".option pop\\n"',
        '    ".popsection\\n"',
        ");",
        "",
    ]
    with open(os.path.join(here, "mldsa_rv32im_asm.inc"), "w", newline="\n") as f:
        f.write("\n".join(out))
    print("wrote mldsa_rv32im_asm.inc, %d lines of assembly" % len(lines))


if __name__ == "__main__":
    main()
