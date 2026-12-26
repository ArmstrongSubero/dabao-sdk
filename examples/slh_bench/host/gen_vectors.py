#!/usr/bin/env python3
#
# gen_vectors.py: download NIST ACVP cases and write ../slh_vectors.h for slh_bench
# Signatures are stored as their SHA-256.
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0

import hashlib
import json
import os
import sys
import urllib.request

ACVP_VERSION = "v1.1.0.40"
ACVP_URL = ("https://raw.githubusercontent.com/usnistgov/ACVP-Server/"
            + ACVP_VERSION + "/gen-val/json-files/")
FILES = [
    "SLH-DSA-keyGen-FIPS205/prompt.json",
    "SLH-DSA-keyGen-FIPS205/expectedResults.json",
    "SLH-DSA-sigGen-FIPS205/prompt.json",
    "SLH-DSA-sigGen-FIPS205/expectedResults.json",
]

HERE = os.path.dirname(os.path.abspath(__file__))
CACHE = os.path.join(HERE, "acvp", ACVP_VERSION)
OUT = os.path.join(HERE, "..", "slh_vectors.h")

# name in the header, ACVP parameter set, signing cases (deterministic, hedged)
SETS = [
    ("S128S", "SLH-DSA-SHA2-128s", 161, 475),
    ("S128F", "SLH-DSA-SHA2-128f", 2, 319),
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


def cases(prompt, results):
    want = {}
    for g in results["testGroups"]:
        for t in g["tests"]:
            want[t["tcId"]] = t
    out = []
    for g in prompt["testGroups"]:
        for t in g["tests"]:
            out.append((g, t, want[t["tcId"]]))
    return out


def carray(name, hexstr):
    b = bytes.fromhex(hexstr)
    if len(b) == 0:
        return "static const uint8_t %s[1] = { 0 };\n" % name
    lines = []
    for i in range(0, len(b), 12):
        lines.append("    " + ", ".join("0x%02X" % x for x in b[i:i + 12]) + ",")
    return ("static const uint8_t %s[%d] = {\n" % (name, len(b))
            + "\n".join(lines) + "\n};\n")


def main():
    fetch()
    kg = cases(load(FILES[0]), load(FILES[1]))
    sg = cases(load(FILES[2]), load(FILES[3]))

    h = []
    h.append("/*\n")
    h.append(" * slh_vectors.h  slh_bench known answers\n")
    h.append(" *\n")
    h.append(" * Made by host/gen_vectors.py from NIST ACVP-Server %s,\n" % ACVP_VERSION)
    h.append(" * gen-val/json-files, SLH-DSA-keyGen-FIPS205 and SLH-DSA-sigGen-FIPS205.\n")
    h.append(" * Do not edit by hand.\n")
    h.append(" */\n\n")
    h.append("#ifndef SLH_VECTORS_H\n#define SLH_VECTORS_H\n\n#include <stdint.h>\n\n")

    for tag, pset, det_id, hedge_id in SETS:
        k = [c for c in kg if c[0]["parameterSet"] == pset][0]
        _, kp, kr = k
        h.append("/* %s, keyGen tcId %d */\n" % (pset, kp["tcId"]))
        h.append(carray("KAT_%s_SK_SEED" % tag, kp["skSeed"]))
        h.append(carray("KAT_%s_SK_PRF" % tag, kp["skPrf"]))
        h.append(carray("KAT_%s_PK_SEED" % tag, kp["pkSeed"]))
        h.append(carray("KAT_%s_PK" % tag, kr["pk"]))
        h.append(carray("KAT_%s_SK" % tag, kr["sk"]))
        h.append("\n")

        for kind, tc in (("DET", det_id), ("HEDGE", hedge_id)):
            g, tp, tr = [c for c in sg if c[1]["tcId"] == tc][0]
            if g["parameterSet"] != pset:
                sys.exit("tcId %d is not %s" % (tc, pset))
            if g["signatureInterface"] != "external" or g["preHash"] != "pure":
                sys.exit("tcId %d is not the external pure interface" % tc)
            if g["deterministic"] != (kind == "DET"):
                sys.exit("tcId %d has the wrong deterministic flag" % tc)
            sig = bytes.fromhex(tr["signature"])
            h.append("/* %s, sigGen tcId %d, %s */\n"
                     % (pset, tc, "deterministic" if kind == "DET" else "hedged"))
            h.append(carray("KAT_%s_%s_SK" % (tag, kind), tp["sk"]))
            h.append(carray("KAT_%s_%s_MSG" % (tag, kind), tp["message"]))
            h.append("#define KAT_%s_%s_MSG_LEN %du\n" % (tag, kind, len(tp["message"]) // 2))
            h.append(carray("KAT_%s_%s_CTX" % (tag, kind), tp["context"]))
            h.append("#define KAT_%s_%s_CTX_LEN %du\n" % (tag, kind, len(tp["context"]) // 2))
            if kind == "HEDGE":
                h.append(carray("KAT_%s_HEDGE_ADDRND" % tag, tp["additionalRandomness"]))
            h.append("#define KAT_%s_%s_SIG_LEN %du\n" % (tag, kind, len(sig)))
            h.append(carray("KAT_%s_%s_SIG_SHA256" % (tag, kind),
                            hashlib.sha256(sig).hexdigest()))
            h.append("\n")

    h.append("#endif\n")

    with open(OUT, "w", newline="\n") as fh:
        fh.write("".join(h))
    print("wrote", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
