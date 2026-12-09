#!/usr/bin/env python3
"""
Smoke test for the dabao-sdk-tools package.

Verifies, on any OS, that an installed package (pip install .) works:

  1. dabao-audit-addresses passes a clean example and flags a forbidden
     address.
  2. dabao-sign-and-uf2 produces a structurally valid, signed UF2 from a
     random firmware image.
  3. dabao-serial-flash and dabao-board-vs-emu start up (their real work
     needs hardware, so only the CLI entry points are exercised).

Usage:
    pip install .
    python tests/smoke_test.py

    # or, without installing, via an ephemeral uvx environment:
    python tests/smoke_test.py --uvx
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]

BASE_ADDR = 0x60060000
FAMILY_ID = 0xA7D76373

UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30

SIG_BLOCK_LEN = 768
# "yumyBao3" written as two little-endian u32 words
SEALED_MAGIC = b"ymuy3oaB"
SEALED_MAGIC_OFFSET = 0x88

PASSED = []
USE_UVX = False


def ok(name):
    PASSED.append(name)
    print(f"PASS: {name}")


def fail(message):
    print(f"FAIL: {message}", file=sys.stderr)
    sys.exit(1)


def tool(name):
    """Return the command prefix that invokes the given console script."""
    if USE_UVX:
        uvx = shutil.which("uvx")
        if uvx is None:
            fail("uvx not found on PATH. Install uv first (https://docs.astral.sh/uv/).")
        return [uvx, "--from", str(REPO_ROOT), name]
    path = shutil.which(name)
    if path is None:
        fail(f"{name} not found on PATH. Run 'pip install .' first.")
    return [path]


def run(args, **kwargs):
    return subprocess.run(args, capture_output=True, text=True, **kwargs)


def test_audit_clean(tmp):
    example = REPO_ROOT / "examples" / "blink"
    result = run(tool("dabao-audit-addresses") + [str(example)])
    if result.returncode != 0:
        fail(f"audit of clean example failed:\n{result.stdout}{result.stderr}")
    ok("audit accepts clean example")


def test_audit_forbidden(tmp):
    bad_dir = tmp / "bad"
    bad_dir.mkdir()
    (bad_dir / "bad.c").write_text(
        "#include <stdint.h>\n"
        "volatile uint32_t *p = (uint32_t *)0x40000000; /* RRC, kills boards */\n"
    )
    result = run(tool("dabao-audit-addresses") + [str(bad_dir)])
    if result.returncode == 0:
        fail("audit did not flag a forbidden address (0x40000000)")
    if "0x40000000" not in result.stdout:
        fail(f"audit output does not mention the address:\n{result.stdout}")
    ok("audit flags forbidden address")


def test_sign_and_uf2(tmp):
    firmware = os.urandom(1024)
    fw_bin = tmp / "fw.bin"
    fw_uf2 = tmp / "fw.uf2"
    fw_bin.write_bytes(firmware)

    result = run(
        tool("dabao-sign-and-uf2")
        + [
            str(fw_bin),
            str(fw_uf2),
            hex(BASE_ADDR),
            hex(FAMILY_ID),
        ]
    )
    if result.returncode != 0:
        fail(f"sign_and_uf2 failed:\n{result.stdout}{result.stderr}")

    data = fw_uf2.read_bytes()
    if len(data) == 0 or len(data) % 512 != 0:
        fail(f"UF2 size {len(data)} is not a multiple of 512")

    payload = b""
    for offset in range(0, len(data), 512):
        block = data[offset : offset + 512]
        m0, m1, _flags, addr, size, seq, _total, family = struct.unpack_from(
            "<8I", block
        )
        if (m0, m1) != (UF2_MAGIC_START0, UF2_MAGIC_START1):
            fail(f"block {seq}: bad start magic")
        if struct.unpack_from("<I", block, 508)[0] != UF2_MAGIC_END:
            fail(f"block {seq}: bad end magic")
        if family != FAMILY_ID:
            fail(f"block {seq}: family id 0x{family:08x} != 0x{FAMILY_ID:08x}")
        if seq == 0 and addr != BASE_ADDR:
            fail(f"first block address 0x{addr:08x} != 0x{BASE_ADDR:08x}")
        payload += block[32 : 32 + size]

    magic = payload[SEALED_MAGIC_OFFSET : SEALED_MAGIC_OFFSET + 8]
    if magic != SEALED_MAGIC:
        fail(f"sealed-fields magic {magic!r} != {SEALED_MAGIC!r}")
    if payload[SIG_BLOCK_LEN : SIG_BLOCK_LEN + len(firmware)] != firmware:
        fail("firmware payload after the signature block is corrupted")
    ok(f"sign_and_uf2 round-trip ({len(data) // 512} UF2 blocks)")


def test_serial_flash_usage(tmp):
    result = run(tool("dabao-serial-flash"))
    if result.returncode == 0:
        fail("serial_flash with no arguments should exit non-zero")
    if "Usage" not in result.stdout + result.stderr:
        fail(f"serial_flash did not print usage:\n{result.stdout}{result.stderr}")
    ok("serial_flash prints usage")


def test_board_vs_emu_help(tmp):
    result = run(tool("dabao-board-vs-emu") + ["--help"])
    if result.returncode != 0:
        fail(f"board_vs_emu --help failed:\n{result.stdout}{result.stderr}")
    ok("board_vs_emu --help works")


def main():
    global USE_UVX
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--uvx",
        action="store_true",
        help="run the tools via 'uvx --from <repo>' instead of installed entry points",
    )
    USE_UVX = parser.parse_args().uvx
    if USE_UVX:
        print(f"Running tools via: uvx --from {REPO_ROOT}\n")

    with tempfile.TemporaryDirectory() as tmpdir:
        tmp = Path(tmpdir)
        test_audit_clean(tmp)
        test_audit_forbidden(tmp)
        test_sign_and_uf2(tmp)
        test_serial_flash_usage(tmp)
        test_board_vs_emu_help(tmp)
    print(f"\nSmoke test OK: {len(PASSED)} checks passed.")


if __name__ == "__main__":
    main()
