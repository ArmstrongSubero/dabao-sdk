#!/usr/bin/env python3
"""
gen_sce_table.py: write sce_hash_consts.h, the table for the SCE hash engine's INIT
The table is from bunnie's bao1x-api and boot0 in xous-core, Apache-2.0.

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage, from this folder
  python3 gen_sce_table.py path/to/xous-core/libs/bao1x-api/src/sce/combohash.rs
"""

import os
import re
import sys

ORDER = ["SHA256_H", "SHA256_K", "SHA512_H", "SHA512_K", "BLK2S_H", "BLK2B_H",
         "BLK2_X", "BLK3_H", "BLK3_X", "RIPMD_H", "RIPMD_K", "RIPMD_X", "RAMSEG_SHA3"]


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    s = open(sys.argv[1]).read()
    s = re.sub(r"/\*.*?\*/", "", s, flags=re.S)
    s = re.sub(r"//[^\n]*", "", s)
    arrs = {}
    for m in re.finditer(r"pub const (\w+): \[u32; (\d+)\] =\s*\[(.*?)\];", s, re.S):
        vals = [int(v, 16) for v in re.findall(r"0x[0-9a-fA-F]+", m.group(3))]
        if len(vals) != int(m.group(2)):
            sys.exit("%s has %d words, expected %s" % (m.group(1), len(vals), m.group(2)))
        arrs[m.group(1)] = vals

    words = []
    starts = {}
    for name in ORDER:
        starts[name] = len(words)
        words += arrs[name]
    if len(words) != 428 or starts["RAMSEG_SHA3"] != 370:
        sys.exit("table is %d words with SHA3 at %d, expected 428 and 370"
                 % (len(words), starts["RAMSEG_SHA3"]))

    out = [
        "/*",
        " * sce_hash_consts.h  SCE hash engine INIT table, made by gen_sce_table.py, do not edit",
        " *",
        " * 428 words in boot0's order, tables from bunnie's bao1x-api combohash.rs",
        " * in xous-core (Apache-2.0). SHA3 tables start at word 370.",
        " */",
        "",
        "#ifndef ROVARI_SCE_HASH_CONSTS_H",
        "#define ROVARI_SCE_HASH_CONSTS_H",
        "",
        "#include <stdint.h>",
        "",
        "#define ROVARI_SCE_HASH_CONST_WORDS 428",
        "",
        "static const uint32_t rovari_sce_hash_consts[ROVARI_SCE_HASH_CONST_WORDS] = {",
    ]
    for name in ORDER:
        out.append("    /* %s, word %d */" % (name, starts[name]))
        vals = arrs[name]
        for i in range(0, len(vals), 6):
            out.append("    " + ", ".join("0x%08xu" % v for v in vals[i:i + 6]) + ",")
    out += ["};", "", "#endif", ""]
    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, "sce_hash_consts.h"), "w", newline="\n") as f:
        f.write("\n".join(out))
    print("wrote sce_hash_consts.h, %d words" % len(words))


if __name__ == "__main__":
    main()
