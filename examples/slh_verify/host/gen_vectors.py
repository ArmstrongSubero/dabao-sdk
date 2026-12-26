#!/usr/bin/env python3
#
# gen_vectors.py: download NIST ACVP cases and write ../slh_vectors.h for slh_verify
# Takes every good signature and six bad ones per parameter set.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0

import json
import os
import sys
import urllib.request

ACVP_VERSION = "v1.1.0.40"
ACVP_URL = ("https://raw.githubusercontent.com/usnistgov/ACVP-Server/"
            + ACVP_VERSION + "/gen-val/json-files/")
FILES = [
    "SLH-DSA-sigVer-FIPS205/prompt.json",
    "SLH-DSA-sigVer-FIPS205/expectedResults.json",
]

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE = os.path.join(HERE, "acvp", ACVP_VERSION)
OUT = os.path.join(HERE, "..", "slh_vectors.h")

# parameter set, index in main.c, tcIds
CASES = [
    ("SLH-DSA-SHA2-128f", 0, [2, 9, 174, 180, 1, 3, 5, 10, 171, 179]),
    ("SLH-DSA-SHA2-128s", 1, [258, 266, 422, 424, 253, 257, 260, 265, 428, 430]),
]


def fetch():
    for f in FILES:
        path = os.path.join(CACHE, f)
        if os.path.exists(path):
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        print("downloading", f)
        with urllib.request.urlopen(ACVP_URL + f) as r:
            data = r.read()
        json.loads(data)
        with open(path, "wb") as out:
            out.write(data)


def load(f):
    with open(os.path.join(CACHE, f)) as fh:
        return json.load(fh)


def carray(name, hexstr):
    b = bytes.fromhex(hexstr)
    if len(b) == 0:
        return "static const uint8_t %s[1] = { 0 };\n" % name
    lines = []
    for i in range(0, len(b), 16):
        lines.append("    " + ",".join("0x%02X" % x for x in b[i:i + 16]) + ",")
    return ("static const uint8_t %s[%d] = {\n" % (name, len(b))
            + "\n".join(lines) + "\n};\n")


def main():
    fetch()
    prompt = load(FILES[0])
    results = load(FILES[1])

    want = {}
    for g in results["testGroups"]:
        for t in g["tests"]:
            want[t["tcId"]] = t["testPassed"]

    found = {}
    for g in prompt["testGroups"]:
        if g.get("preHash") == "preHash":
            continue
        for t in g["tests"]:
            found[t["tcId"]] = (g, t)

    h = []
    rows = []
    h.append("/*\n")
    h.append(" * slh_vectors.h  slh_verify NIST cases\n")
    h.append(" *\n")
    h.append(" * Made by host/gen_vectors.py from NIST ACVP-Server %s,\n" % ACVP_VERSION)
    h.append(" * gen-val/json-files, SLH-DSA-sigVer-FIPS205. Do not edit by hand.\n")
    h.append(" */\n\n")
    h.append("#ifndef SLH_VECTORS_H\n#define SLH_VECTORS_H\n\n")
    h.append("#include <stdint.h>\n\n")

    for pset, index, ids in CASES:
        for tc in ids:
            if tc not in found:
                sys.exit("tcId %d not found" % tc)
            g, t = found[tc]
            if g["parameterSet"] != pset:
                sys.exit("tcId %d is not %s" % (tc, pset))
            internal = g["signatureInterface"] == "internal"
            ctx = t.get("context", "")
            h.append("/* %s, sigVer tcId %d, %s interface, %s */\n"
                     % (pset, tc, "internal" if internal else "external",
                        "valid" if want[tc] else "to be rejected"))
            h.append(carray("TC%d_PK" % tc, t["pk"]))
            h.append(carray("TC%d_MSG" % tc, t["message"]))
            h.append(carray("TC%d_CTX" % tc, ctx))
            h.append(carray("TC%d_SIG" % tc, t["signature"]))
            h.append("\n")
            rows.append("    { %d, %d, %d, %d, TC%d_PK, TC%d_MSG, %du, TC%d_CTX, %du, TC%d_SIG, %du },\n"
                        % (index, tc, 1 if internal else 0, 1 if want[tc] else 0,
                           tc, tc, len(t["message"]) // 2, tc, len(ctx) // 2,
                           tc, len(t["signature"]) // 2))

    h.append("typedef struct {\n")
    h.append("    int            set;\n")
    h.append("    int            tc;\n")
    h.append("    int            internal;\n")
    h.append("    int            valid;\n")
    h.append("    const uint8_t *pk;\n")
    h.append("    const uint8_t *msg;\n")
    h.append("    uint32_t       msg_len;\n")
    h.append("    const uint8_t *ctx;\n")
    h.append("    uint32_t       ctx_len;\n")
    h.append("    const uint8_t *sig;\n")
    h.append("    uint32_t       sig_len;\n")
    h.append("} slh_case_t;\n\n")
    h.append("static const slh_case_t s_cases[] = {\n")
    h.extend(rows)
    h.append("};\n\n")
    h.append("#define SLH_CASES (sizeof(s_cases) / sizeof(s_cases[0]))\n\n")
    h.append("#endif\n")

    with open(OUT, "w", newline="\n") as fh:
        fh.write("".join(h))
    print("wrote", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
