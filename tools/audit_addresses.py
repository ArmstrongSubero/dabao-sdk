#!/usr/bin/env python3
"""
audit_addresses.py: refuse source code that names a board killing address

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage:
  python3 audit_addresses.py <file or folder> [...]

Exit status is 1 when something is found.

Refused as hex literals, comments are ignored
  0x40000000 to 0x4000FFFF   RRC, the RRAM controller
  0x40040000 to 0x4007FFFF   CGU, sysctrl, EVC, WDT, ATIMER, AON, RTC
  0x60000000 to 0x6005FFFF   boot0 and boot1
  0x603DA000 to 0x603FFFFF   one way counters, access control, key slots

Also refused
  the register macros for those blocks
  writes of satp or of the whole mstatus, they turn the MMU block off
  the BIO filter registers, use bio_allow_range()

The ATimer registers are allowed. A file that needs the rest goes in
LOCK_ALLOWED below.

Run it on application code. The SDK drivers reach some of these on purpose.
"""

import fnmatch
import os
import re
import sys

REGIONS = (
    (0x40000000, 0x40010000, "the RRAM controller (RRC)"),
    (0x40040000, 0x40080000, "the boot chain register region (CGU, WDT, ATIMER, AON, RTC)"),
    (0x60000000, 0x60060000, "boot0 and boot1"),
    (0x603DA000, 0x60400000, "the one way counters and key slots"),
)

NAMES = ("RRC_BASE", "RRC_CR", "ATIMER_BASE", "ATIMER_AO_BASE")
DRIVER_ONLY = ("BAO_DRIVER_READ32", "BAO_DRIVER_WRITE32", "BAO_DRIVER",
               "bao_open_read32", "bao_open_write32")
NAME_PREFIXES = ("CGU_", "PMU_", "AON_", "RTC_", "WDT_")

ATIMER_REGS = frozenset(base + off
                        for base in (0x40043000, 0x40063000)
                        for off in range(0x00, 0x28, 4))

PUBLIC_SLOTS = (0x603E0000, 0x603E0040)

LOCK_ALLOWED = ("*/freertos/portable/portASM.S",
                "*/freertos/portable/portContext.h",
                "*/examples/guard_check/main.c",
                "*/examples/bio_filter/main.c",
                "*/mmu_vm/main.c",
                "*/230[1-6]_*.c")

EXTENSIONS = (".c", ".h", ".cpp", ".hpp", ".cc", ".rova", ".S", ".s", ".inc")

_HEX = re.compile(r'\b0[xX]([0-9a-fA-F]{1,8})[uUlL]*\b')
_DRIVER = re.compile(r'\b(' + '|'.join(DRIVER_ONLY) + r')\b')
_ASM_ADDR = re.compile(r'\b(lui|li)\s+\w+\s*,\s*0[xX]([0-9a-fA-F]{1,8})\b')
_CSR = r'(mstatus|satp|0x300|0x180)\b'
_LOCK = tuple(re.compile(p, re.IGNORECASE) for p in (
    r'\bcsrwi?\s+' + _CSR,
    r'\bcsrrwi?\s+[^\s,]+\s*,\s*' + _CSR,
    r'\bcsr[sc]i?\s+(satp|0x180)\b',
    r'\bcsrr[sc]i?\s+[^\s,]+\s*,\s*(satp|0x180)\b',
    r'\b(?:csr_?write|write_?csr)\s*\(\s*(?:csr_)?' + _CSR,
    r'\b__set_(mstatus|satp)\b'))
_BIO_LOCK = re.compile(r'\b(BIO_CONFIG_DISABLE_FILTER_(?:MEM|PERI)\b|'
                       r'BIO_SFR_(?:FILTER_(?:BASE|BOUNDS)_[0-3]|(?:MEM|PERI)_GUTTER)'
                       r'(?=\s*[|&^+-]?=(?!=)))')
_NAME = re.compile(r'\b(' + '|'.join(NAMES) + r'|(?:' + '|'.join(NAME_PREFIXES) + r')[A-Z0-9_]+)\b')


def _strip_comments(text, strings=False):
    """Blank out comments, and string contents unless strings is set."""
    out = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        if c == '/' and i + 1 < n and text[i + 1] == '/':
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif c == '/' and i + 1 < n and text[i + 1] == '*':
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(''.join('\n' if ch == '\n' else ' ' for ch in text[i:j]))
            i = j
        elif c in '"\'':
            j = i + 1
            while j < n and text[j] != c and text[j] != '\n':
                j += 2 if text[j] == '\\' else 1
            inside = text[i + 1:j] if strings else ' ' * (j - i - 1)
            out.append(c + inside + (text[j] if j < n else ''))
            i = j + 1
        else:
            out.append(c)
            i += 1
    return ''.join(out)


def _region(value):
    if value in ATIMER_REGS:
        return None
    if PUBLIC_SLOTS[0] <= value < PUBLIC_SLOTS[1]:
        return "the serial number and UUID slots, read them with bao_public_slot() from bao/bao_forbidden.h"
    for lo, hi, name in REGIONS:
        if lo <= value < hi:
            return name
    return None


def scan_file(path):
    """Return a list of (path, line, text, reason) for one file."""
    try:
        with open(path, 'r', encoding='utf-8', errors='replace') as f:
            raw = f.read()
    except OSError:
        return []
    code = _strip_comments(raw)
    with_strings = _strip_comments(raw, strings=True)
    raw_lines = raw.splitlines()
    hits = []
    for lineno, line in enumerate(code.splitlines(), 1):
        shown = raw_lines[lineno - 1].strip() if lineno <= len(raw_lines) else line.strip()
        for m in _HEX.finditer(line):
            name = _region(int(m.group(1), 16))
            if name:
                hits.append((path, lineno, shown,
                             "0x%s is in %s" % (m.group(1).upper(), name)))
        for m in _NAME.finditer(line):
            hits.append((path, lineno, shown, "%s names a boot chain block" % m.group(1)))
        for m in _DRIVER.finditer(line):
            hits.append((path, lineno, shown, "%s is for the SDK's own drivers" % m.group(1)))
    full = os.path.abspath(path).replace(os.sep, '/')
    lock = not any(fnmatch.fnmatch(full, p) for p in LOCK_ALLOWED)
    for lineno, line in enumerate(with_strings.splitlines(), 1):
        for m in _ASM_ADDR.finditer(line):
            value = int(m.group(2), 16)
            if m.group(1) == 'lui':
                value = (value << 12) & 0xFFFFFFFF
            elif path.lower().endswith('.s'):
                continue
            name = _region(value)
            if name:
                hits.append((path, lineno, raw_lines[lineno - 1].strip(),
                             "0x%08X is in %s" % (value, name)))
        for m in filter(None, (p.search(line) for p in _LOCK if lock)):
            hits.append((path, lineno, raw_lines[lineno - 1].strip(),
                         "a write of %s can turn off the block on the boot chain region" % m.group(1)))
    for lineno, line in enumerate(code.splitlines(), 1):
        for m in _BIO_LOCK.finditer(line) if lock else ():
            hits.append((path, lineno, raw_lines[lineno - 1].strip(),
                         "%s can let a BIO core into the boot chain region, use bio_allow_range()"
                         % m.group(1)))
    return hits


def scan_paths(paths, skip_dirs=()):
    """Scan files and folders. skip_dirs are folder names left out."""
    hits = []
    for p in paths:
        if os.path.isfile(p):
            if p.endswith(EXTENSIONS):
                hits.extend(scan_file(p))
            continue
        for root, dirs, files in os.walk(p):
            dirs[:] = [d for d in dirs if d not in skip_dirs and not d.startswith('.')]
            for fn in sorted(files):
                if fn.endswith(EXTENSIONS):
                    hits.extend(scan_file(os.path.join(root, fn)))
    return hits


def main():
    if len(sys.argv) < 2:
        print("Usage: %s <file or folder> [...]" % sys.argv[0])
        sys.exit(2)
    hits = scan_paths(sys.argv[1:])
    for path, line, text, reason in hits:
        print("%s:%d: %s" % (path, line, reason))
        print("    %s" % text)
    if hits:
        if any("can turn off the block" in h[3] or "can let a BIO core" in h[3] for h in hits):
            print("A program that has to do this goes in LOCK_ALLOWED in tools/audit_addresses.py.")
        print("%d forbidden address reference(s). Nothing should be built from this." % len(hits))
        sys.exit(1)
    print("No forbidden addresses found.")


if __name__ == '__main__':
    main()
