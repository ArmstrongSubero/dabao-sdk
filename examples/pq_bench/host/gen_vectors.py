#!/usr/bin/env python3
"""
gen_vectors.py: make ../pq_vectors.h, the known answers for pq_bench
Outputs are checked against OpenSSL and kyber-py before anything is written.

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage, from this folder
  pip install cryptography kyber-py
  python3 gen_vectors.py
"""

import hashlib
import os
import subprocess
import sys
import tempfile

from cryptography.hazmat.primitives.asymmetric import mldsa, mlkem
from kyber_py.ml_kem import ML_KEM_512, ML_KEM_768, ML_KEM_1024

KEM_SEED = bytes((i * 7 + 1) & 0xFF for i in range(64))
KEM_COINS = bytes((i * 13 + 5) & 0xFF for i in range(32))
DSA_SEED = bytes((i * 29 + 3) & 0xFF for i in range(32))
MESSAGE = b"Rovari PQ on the Dabao"


def run_host():
    here = os.path.dirname(os.path.abspath(__file__))
    with tempfile.TemporaryDirectory() as tmp:
        exe = os.path.join(tmp, "gen_vectors")
        cc = os.environ.get("CC", "cc")
        subprocess.check_call([cc, "-O2", "-Wall", "-Wextra", "-o", exe,
                               os.path.join(here, "gen_vectors.c")])
        out = subprocess.check_output([exe, KEM_SEED.hex(), KEM_COINS.hex(),
                                       DSA_SEED.hex(), MESSAGE.hex()], text=True)
    vals = {}
    for line in out.splitlines():
        name, hexval = line.split()
        vals[name] = bytes.fromhex(hexval)
    return vals


def check(ok, what):
    print("%s %s" % ("PASS" if ok else "FAIL", what))
    if not ok:
        sys.exit("stopped, pq_vectors.h not written")


def c_bytes(name, b):
    lines = ["static const uint8_t %s[%d] = {" % (name, len(b))]
    for i in range(0, len(b), 12):
        lines.append("    " + ", ".join("0x%02x" % x for x in b[i:i + 12]) + ",")
    lines.append("};")
    return "\n".join(lines)


KEM_SIZES = {512: (800, 1632, 768), 768: (1184, 2400, 1088), 1024: (1568, 3168, 1568)}
DSA_SIZES = {44: (1312, 2560, 2420), 65: (1952, 4032, 3309), 87: (2592, 4896, 4627)}
KYBER = {512: ML_KEM_512, 768: ML_KEM_768, 1024: ML_KEM_1024}
OSSL_KEM = {768: mlkem.MLKEM768PrivateKey, 1024: mlkem.MLKEM1024PrivateKey}
OSSL_DSA = {44: mldsa.MLDSA44PrivateKey, 65: mldsa.MLDSA65PrivateKey,
            87: mldsa.MLDSA87PrivateKey}


def main():
    v = run_host()
    h = lambda b: hashlib.sha256(b).digest()

    parts = [
        "/*",
        " * pq_vectors.h, made by host/gen_vectors.py, do not edit",
        " *",
        " * Seeds, message and expected outputs for the known answer checks in",
        " * main.c, for all three parameter sets of ML-KEM and of ML-DSA. The",
        " * outputs come from a host build of the same sources and were checked",
        " * against OpenSSL and kyber-py before this file was written. Large",
        " * outputs are stored as their SHA-256.",
        " */",
        "",
        "#ifndef PQ_VECTORS_H",
        "#define PQ_VECTORS_H",
        "",
        "#include <stdint.h>",
        "",
        c_bytes("KAT_KEM_SEED", KEM_SEED),
        c_bytes("KAT_KEM_COINS", KEM_COINS),
        c_bytes("KAT_DSA_SEED", DSA_SEED),
        c_bytes("KAT_MESSAGE", MESSAGE),
        "",
    ]

    for n in (512, 768, 1024):
        pk, sk, ct = v["kem_pk%d" % n], v["kem_sk%d" % n], v["kem_ct%d" % n]
        ss, rej = v["kem_ss%d" % n], v["kem_ss_reject%d" % n]
        bad = bytes([ct[0] ^ 1]) + ct[1:]

        check((len(pk), len(sk), len(ct)) == KEM_SIZES[n] and len(ss) == 32,
              "ML-KEM-%d sizes match FIPS 203" % n)

        ek, dk = KYBER[n].key_derive(KEM_SEED)
        check(ek == pk and dk == sk,
              "ML-KEM-%d key pair from the seed matches kyber-py" % n)
        check(KYBER[n].decaps(dk, ct) == ss,
              "kyber-py decapsulates our ML-KEM-%d ciphertext to our shared secret" % n)
        check(KYBER[n].decaps(dk, bad) == rej,
              "kyber-py gives our ML-KEM-%d implicit rejection secret" % n)

        if n in OSSL_KEM:
            o = OSSL_KEM[n].from_seed_bytes(KEM_SEED)
            check(o.public_key().public_bytes_raw() == pk,
                  "ML-KEM-%d public key from the seed matches OpenSSL" % n)
            check(o.decapsulate(ct) == ss,
                  "OpenSSL decapsulates our ML-KEM-%d ciphertext to our shared secret" % n)
            check(o.decapsulate(bad) == rej,
                  "OpenSSL gives our ML-KEM-%d implicit rejection secret" % n)

        parts += [
            c_bytes("KAT_KEM%d_PK_SHA256" % n, h(pk)),
            c_bytes("KAT_KEM%d_SK_SHA256" % n, h(sk)),
            c_bytes("KAT_KEM%d_CT_SHA256" % n, h(ct)),
            c_bytes("KAT_KEM%d_SS" % n, ss),
            c_bytes("KAT_KEM%d_SS_REJECT" % n, rej),
            "",
        ]

    for n in (44, 65, 87):
        pk, sk, sig = v["dsa_pk%d" % n], v["dsa_sk%d" % n], v["dsa_sig%d" % n]

        check((len(pk), len(sk), len(sig)) == DSA_SIZES[n],
              "ML-DSA-%d sizes match FIPS 204" % n)

        o = OSSL_DSA[n].from_seed_bytes(DSA_SEED)
        opk = o.public_key()
        check(opk.public_bytes_raw() == pk,
              "ML-DSA-%d public key from the seed matches OpenSSL" % n)
        try:
            opk.verify(sig, MESSAGE)
            ok = True
        except Exception:
            ok = False
        check(ok, "OpenSSL accepts our deterministic ML-DSA-%d signature" % n)

        parts += [
            c_bytes("KAT_DSA%d_PK_SHA256" % n, h(pk)),
            c_bytes("KAT_DSA%d_SK_SHA256" % n, h(sk)),
            c_bytes("KAT_DSA%d_SIG_SHA256" % n, h(sig)),
            "",
        ]

    parts += ["#endif", ""]
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "pq_vectors.h")
    with open(out, "w", newline="\n") as f:
        f.write("\n".join(parts))
    print("wrote pq_vectors.h")


if __name__ == "__main__":
    main()
