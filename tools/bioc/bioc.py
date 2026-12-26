#!/usr/bin/env python3
#
# bioc.py: builds a program for a BIO core from C or assembly
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Gives a C header for the Dabao SDK, a Python file for baobio and a listing.

import argparse
import ast
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PREFIX = os.environ.get("CROSS", "riscv-none-elf-")

CORE_BYTES = 4096
STACK_BYTES = 256

FIFO_OR_EVENT = (16, 17, 18, 19, 30)
QUANTUM = 20

ABI = {
    "zero": 0, "ra": 1, "sp": 2, "gp": 3, "tp": 4, "t0": 5, "t1": 6,
    "t2": 7, "s0": 8, "fp": 8, "s1": 9, "a0": 10, "a1": 11, "a2": 12,
    "a3": 13, "a4": 14, "a5": 15,
}

SCRATCH = "tp"

REGIONS = (
    (0x40000000, 0x40010000, "the RRAM controller"),
    (0x40040000, 0x40080000, "the boot chain registers"),
    (0x60000000, 0x60060000, "boot0 and boot1"),
    (0x603DA000, 0x60400000, "the one way counters and key slots"),
)

START = """
    .section .init
    .globl _start
_start:
    lui   sp, %d
    jal   ra, main
bioc_hang:
    jal   zero, bioc_hang
"""

LINK_C = """
ENTRY(_start)
SECTIONS
{
    . = 0;
    .text : { KEEP(*(.init)) *(.text .text.*) }
    bioc_text_end = .;
    .data : { *(.rodata .rodata.*) *(.srodata .srodata.*)
              *(.data .data.*) *(.sdata .sdata.*) }
    .bss : { *(.bss .bss.*) *(.sbss .sbss.*) *(COMMON) }
    bioc_image_end = .;
    /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note.*) *(.eh_frame) }
}
"""

LINK_ASM = """
SECTIONS
{
    . = 0;
    .text : { *(.text .text.*) }
    bioc_text_end = .;
    bioc_image_end = .;
    /DISCARD/ : { *(.comment) *(.riscv.attributes) *(.note.*) }
}
"""

RUNTIME = r"""
__attribute__((noinline)) unsigned __udivsi3(unsigned n, unsigned d)
{
    unsigned q = 0, bit = 1;

    if (d == 0) {
        return 0xFFFFFFFFu;
    }

    while (d < n && !(d & 0x80000000u)) {
        d <<= 1;
        bit <<= 1;
    }

    while (bit) {
        if (n >= d) {
            n -= d;
            q |= bit;
        }

        d >>= 1;
        bit >>= 1;
    }

    return q;
}

__attribute__((noinline)) unsigned __umodsi3(unsigned n, unsigned d)
{
    return d ? n - __udivsi3(n, d) * d : n;
}

__attribute__((noinline)) int __divsi3(int n, int d)
{
    unsigned q = __udivsi3(n < 0 ? 0u - (unsigned)n : (unsigned)n,
                           d < 0 ? 0u - (unsigned)d : (unsigned)d);

    return ((n < 0) != (d < 0)) ? -(int)q : (int)q;
}

__attribute__((noinline)) int __modsi3(int n, int d)
{
    return d ? n - __divsi3(n, d) * d : n;
}
"""


class BuildError(Exception):
    pass


def run(args, **kw):
    try:
        return subprocess.run(args, check=True, capture_output=True,
                              text=True, **kw).stdout
    except FileNotFoundError:
        raise BuildError("cannot find %s, put the RISC V toolchain on the "
                         "PATH or set CROSS" % args[0])
    except subprocess.CalledProcessError as e:
        raise BuildError((e.stderr or e.stdout).strip())


def compile_c(path, tmp, opt, source=None):
    wrap = os.path.join(tmp, "unit.c")

    if source is None:
        source = '#include "%s"\n' % os.path.abspath(path).replace("\\", "/")

    with open(wrap, "w") as f:
        f.write(source)
        f.write(RUNTIME)

    out = os.path.join(tmp, "unit.s")

    run([PREFIX + "gcc", "-march=rv32em", "-mabi=ilp32e", "-mno-div",
         "-O" + opt, "-S", "-ffreestanding", "-fno-jump-tables",
         "-fno-tree-loop-distribute-patterns", "-msmall-data-limit=0",
         "-fno-asynchronous-unwind-tables", "-ffunction-sections",
         "-fdata-sections", "-fno-pic", "-Wall", "-I", HERE,
         "-I", os.path.dirname(os.path.abspath(path)), "-o", out, wrap])

    lines = []

    for line in open(out).read().split("\n"):
        s = line.strip()

        if s.startswith((".attribute", ".file", ".ident", ".option")):
            continue

        m = re.match(r"(\s*)(call|tail)\s+(\S+)$", line)

        if m:
            reg = "ra" if m.group(2) == "call" else "zero"
            line = "%sjal\t%s,%s" % (m.group(1), reg, m.group(3))

        lines.append(line)

    return lines


def is_instruction(line):
    s = line.strip()

    return bool(s) and not s.startswith((".", "#")) and not s.endswith(":")


def link(lines, tmp, from_c):
    src = os.path.join(tmp, "prog.s")
    obj = os.path.join(tmp, "prog.o")
    elf = os.path.join(tmp, "prog.elf")
    script = os.path.join(tmp, "prog.ld")
    tagged = [".option norelax"]

    if not from_c:
        tagged.append(".text")

    for n, line in enumerate(lines):
        if from_c and is_instruction(line):
            tagged.append("bioc_L%d:" % n)

        tagged.append(line)

    open(src, "w").write("\n".join(tagged) + "\n")
    open(script, "w").write(LINK_C if from_c else LINK_ASM)

    run([PREFIX + "as", "-march=rv32im", "-mabi=ilp32", "-o", obj, src])

    args = [PREFIX + "ld", "-m", "elf32lriscv", "-T", script, "-o", elf, obj]

    if from_c:
        args.insert(1, "--gc-sections")

    run(args)

    return elf


def symbols(elf):
    table = {}

    for line in run([PREFIX + "nm", elf]).split("\n"):
        parts = line.split()

        if len(parts) == 3:
            table[parts[2]] = int(parts[0], 16)

    return table


def disassemble(elf):
    dump = run([PREFIX + "objdump", "-d", "-M", "no-aliases,numeric", elf])
    rows = []

    for line in dump.split("\n"):
        m = re.match(r"\s*([0-9a-f]+):\s+([0-9a-f]{8})\s+(.*)", line)

        if not m:
            continue

        text = re.sub(r"\s*#.*$", "", m.group(3))
        text = re.sub(r"\s+", " ", text.replace("\t", " ")).strip()
        text = re.sub(r"\s*<[^>]*>", "", text)
        rows.append((int(m.group(1), 16), int(m.group(2), 16), text))

    return rows


def region_of(value):
    for low, high, what in REGIONS:
        if low <= value < high:
            return what

    return None


def reg_number(name):
    return ABI[name] if name in ABI else int(name[1:])


def addi_word(rd, rs, imm):
    return ((imm & 0xFFF) << 20) | (reg_number(rs) << 15) \
        | (reg_number(rd) << 7) | 0x13


def lui_word(rd, hi):
    return ((hi & 0xFFFFF) << 12) | (reg_number(rd) << 7) | 0x37


def clean(word):
    f1, f2 = (word >> 15) & 31, (word >> 20) & 31

    if region_of(word):
        return False

    if (word & 0x7F) == 0x37:
        return f1 not in FIFO_OR_EVENT and QUANTUM not in (f1, f2)

    return f2 != QUANTUM


def uses_rs2(word):
    op = word & 0x7F

    return op in (0x63, 0x23, 0x33)


def known(word):
    op, f3, f7 = word & 0x7F, (word >> 12) & 7, word >> 25

    if op in (0x37, 0x17, 0x6F):
        return True

    if op == 0x67:
        return f3 == 0

    if op == 0x63:
        return f3 not in (2, 3)

    if op == 0x03:
        return f3 in (0, 1, 2, 4, 5)

    if op == 0x23:
        return f3 <= 2

    if op == 0x13:
        if f3 == 1:
            return f7 == 0

        if f3 == 5:
            return f7 in (0, 0x20)

        return True

    if op == 0x33:
        if f7 == 0:
            return True

        if f7 == 0x20:
            return f3 in (0, 5)

        return f7 == 1 and f3 < 4

    return word == 0x00100073


def hazards(word, text):
    """Why this instruction would make the core do something unasked."""
    if not known(word):
        return ["not an instruction the core runs"]

    args = text.split(" ", 1)[1] if " " in text else ""
    named = set(int(r) for r in re.findall(r"\bx(\d+)\b", args))
    f1, f2 = (word >> 15) & 31, (word >> 20) & 31
    why = []

    if QUANTUM in (f1, f2) and QUANTUM not in named:
        why.append("would wait for a quantum")

    if f1 in FIFO_OR_EVENT and f1 not in named:
        why.append("bits 19:15 would read x%d" % f1)

    if uses_rs2(word) and f2 in FIFO_OR_EVENT and f2 not in named:
        why.append("bits 24:20 would read x%d" % f2)

    if region_of(word):
        why.append("its word 0x%08X reads as an address in %s to the SDK's "
                   "address check" % (word, region_of(word)))

    return why


def image_words(elf, tmp):
    raw = os.path.join(tmp, "prog.bin")

    run([PREFIX + "objcopy", "-O", "binary",
         "--set-section-flags", ".bss=alloc,load,contents", elf, raw])

    data = open(raw, "rb").read()
    data += b"\x00" * (-len(data) % 4)

    return [int.from_bytes(data[i:i + 4], "little")
            for i in range(0, len(data), 4)]


def check(elf, tmp):
    table = symbols(elf)
    text_end = table["bioc_text_end"]
    found = []

    for addr, word, text in disassemble(elf):
        if addr >= text_end:
            continue

        why = hazards(word, text)

        if why:
            found.append((addr, word, text, why))

    for i, word in enumerate(image_words(elf, tmp)):
        if 4 * i >= text_end and region_of(word):
            raise BuildError("the data word 0x%08X at 0x%03X reads as an "
                             "address in %s, and the SDK's address check "
                             "refuses it" % (word, 4 * i, region_of(word)))

    return found


def fits(value):
    return -2048 <= value <= 2047


def risky(value):
    return (value & 31) == QUANTUM


def add_const(rd, rs, value):
    for step in (0, 1, -1, 2, -2, 4, -4, 8, -8, 16, -16):
        first = value - step

        if not fits(first) or not clean(addi_word(rd, rs, first)):
            continue

        if step == 0:
            return ["\taddi\t%s,%s,%d" % (rd, rs, first)]

        if clean(addi_word(rd, rd, step)):
            return ["\taddi\t%s,%s,%d" % (rd, rs, first),
                    "\taddi\t%s,%s,%d" % (rd, rd, step)]

    raise BuildError("no clean way to add %d" % value)


def load_const(rd, value):
    value &= 0xFFFFFFFF
    signed = value - (1 << 32) if value & 0x80000000 else value

    if fits(signed):
        return add_const(rd, "zero", signed)

    lo = ((value & 0xFFF) ^ 0x800) - 0x800
    hi = ((value - lo) >> 12) & 0xFFFFF

    if clean(lui_word(rd, hi)):
        out = ["\tlui\t%s,%d" % (rd, hi)]

        if lo:
            out += add_const(rd, rd, lo)

        return out

    out = add_const(rd, "zero", (value >> 24) & 0xFF)

    for shift in (16, 8, 0):
        out.append("\tslli\t%s,%s,8" % (rd, rd))
        part = (value >> shift) & 0xFF

        if part:
            out += add_const(rd, rd, part)

    return out


def number(text):
    try:
        return int(text, 0)
    except ValueError:
        return None


def repair(line, addr_of):
    """Lines that do the same work without the unasked effect."""
    m = re.match(r"\s*(\S+)\s*(.*)$", line)
    op, args = m.group(1), [a.strip() for a in m.group(2).split(",")]

    if op in ("j", "jal"):
        return [line, "\tnop"]

    if op in ("beqz", "bnez"):
        return ["\t%s\tzero,%s,%s" % (op[:3], args[0], args[1])]

    if op in ("beq", "bne") and len(args) == 3:
        return ["\t%s\t%s,%s,%s" % (op, args[1], args[0], args[2])]

    if op in ("bltz", "bgez"):
        return ["\taddi\t%s,zero,0" % SCRATCH,
                "\t%s\t%s,%s,%s" % (op[:3], args[0], SCRATCH, args[1])]

    if op in ("blt", "bge", "bltu", "bgeu") and len(args) == 3 \
            and args[1] in ("zero", "x0"):
        return ["\taddi\t%s,zero,0" % SCRATCH,
                "\t%s\t%s,%s,%s" % (op, args[0], SCRATCH, args[2])]

    if op == "li":
        return load_const(args[0], number(args[1]))

    if op == "addi" and number(args[2]) is not None:
        return add_const(args[0], args[1], number(args[2]))

    if op in ("andi", "ori", "xori", "slti", "sltiu") \
            and number(args[2]) is not None:
        plain = {"andi": "and", "ori": "or", "xori": "xor",
                 "slti": "slt", "sltiu": "sltu"}[op]

        return load_const(SCRATCH, number(args[2])) + [
            "\t%s\t%s,%s,%s" % (plain, args[0], args[1], SCRATCH)]

    if op in ("slli", "srli", "srai") and number(args[2]) is not None:
        return ["\t%s\t%s,%s,%d" % (op, args[0], args[1], number(args[2]) - 1),
                "\t%s\t%s,%s,1" % (op, args[0], args[0])]

    load = re.match(r"(.+)\((\w+)\)$", args[1]) if len(args) == 2 else None

    if op in ("sw", "sh", "sb") and load and number(load.group(1)) is not None:
        return ["\taddi\t%s,%s,4" % (SCRATCH, load.group(2)),
                "\t%s\t%s,%d(%s)" % (op, args[0], number(load.group(1)) - 4,
                                      SCRATCH)]

    if op in ("lw", "lh", "lb", "lhu", "lbu") and load:
        where, base = load.group(1), load.group(2)

        if number(where) is not None:
            return ["\taddi\t%s,%s,4" % (SCRATCH, base),
                    "\t%s\t%s,%d(%s)" % (op, args[0], number(where) - 4,
                                         SCRATCH)]

        lo = re.match(r"%lo\((.+)\)$", where)

        if lo:
            step = lo_step(lo.group(1), addr_of)

            if step:
                return ["\taddi\t%s,%s,%d" % (SCRATCH, base, step),
                        "\t%s\t%s,%%lo(%s-%d)(%s)" % (op, args[0], lo.group(1),
                                                      step, SCRATCH)]

    lo = re.match(r"%lo\((.+)\)$", args[2]) if len(args) == 3 else None

    if op == "addi" and lo:
        step = lo_step(lo.group(1), addr_of)

        if step:
            return ["\taddi\t%s,%s,%%lo(%s-%d)" % (args[0], args[1],
                                                   lo.group(1), step),
                    "\taddi\t%s,%s,%d" % (args[0], args[0], step)]

    return None


def lo_step(expr, addr_of):
    m = re.match(r"([A-Za-z_.$][\w.$]*)((?:\s*[+-]\s*\d+)*)$", expr)

    if not m or m.group(1) not in addr_of:
        return None

    addr = addr_of[m.group(1)] + sum(
        int(part.replace(" ", ""))
        for part in re.findall(r"[+-]\s*\d+", m.group(2)))

    # The lines added here push whatever lies behind them 4 bytes on, so
    # a step has to leave a clean number with and without that push.
    for step in (1, 2, 8, 3, 5, 6, 7, 12):
        for push in (0, 4):
            value = addr + push - step
            same_page = ((addr + push + 0x800) >> 12) == ((value + 0x800) >> 12)

            if not same_page or (value & 31) in FIFO_OR_EVENT \
                    or (value & 31) == QUANTUM:
                break
        else:
            return step

    return None


def named_addresses(path):
    """Hex numbers in the source that the SDK's address check refuses."""
    text = open(path, encoding="utf-8", errors="replace").read()
    text = re.sub(r"/\*.*?\*/", lambda m: re.sub(r"[^\n]", " ", m.group(0)),
                  text, flags=re.S)
    text = re.sub(r"//[^\n]*", "", text)

    if not path.lower().endswith(".c"):
        text = re.sub(r"#[^\n]*", "", text)

    found = []

    for n, line in enumerate(text.split("\n"), 1):
        for m in re.finditer(r"\b0[xX]([0-9a-fA-F]{1,8})[uUlL]*\b", line):
            what = region_of(int(m.group(1), 16))

            if what:
                found.append("line %d: 0x%s is in %s"
                             % (n, m.group(1).upper(), what))

    return found


def build(path, opt="s", raw=False, source=None):
    tmp = tempfile.mkdtemp(prefix="bioc_")
    from_c = source is not None or path.lower().endswith(".c")
    notes = []
    named = named_addresses(path)

    if named:
        raise BuildError("\n".join(named) + "\na BIO program must not name "
                         "an address in the boot chain or the key region")

    if from_c:
        start = (START % (CORE_BYTES >> 12)).split("\n")
        lines = start + compile_c(path, tmp, opt, source)
    else:
        lines = open(path).read().split("\n")

    for _ in range(400):
        elf = link(lines, tmp, from_c)
        found = [] if raw else check(elf, tmp)

        if not found:
            break

        if not from_c:
            raise BuildError("\n".join(
                "0x%03X %s: %s" % (a, t, ", ".join(w))
                for a, w_, t, w in found)
                + "\nbioc leaves assembly as written, so change these "
                "lines by hand")

        table = symbols(elf)
        line_at = dict((v, int(k[6:])) for k, v in table.items()
                       if k.startswith("bioc_L"))
        addr, word, text, why = found[0]

        if addr not in line_at:
            raise BuildError("0x%03X %s: %s" % (addr, text, ", ".join(why)))

        n = line_at[addr]
        new = repair(lines[n], table)

        if new is None:
            raise BuildError("0x%03X %s: %s, and bioc has no way round it"
                             % (addr, text, ", ".join(why)))

        notes.append("0x%03X %s: %s" % (addr, text, ", ".join(why)))
        lines[n:n + 1] = new
    else:
        raise BuildError("could not settle the program after 400 tries")

    table = symbols(elf)
    image_end = table["bioc_image_end"]
    room = CORE_BYTES - (STACK_BYTES if from_c else 0)

    if image_end > room:
        raise BuildError("program is %d bytes and the core has room for %d"
                         % (image_end, room))

    words = image_words(elf, tmp)
    text = dict((a, t) for a, w, t in disassemble(elf)
                if a < table["bioc_text_end"])

    return words, text, notes


def strip_comments(text):
    def blank(m):
        return re.sub(r"[^\n]", " ", m.group(0))

    text = re.sub(r"/\*.*?\*/", blank, text, flags=re.S)

    return re.sub(r"//[^\n]*", blank, text)


def functions_in(text):
    """Name to (start, end) of every function defined in a C file."""
    found, depth, i = {}, 0, 0
    head = re.compile(r"(?:^|[;}\n])\s*((?:[A-Za-z_][\w\s\*]*?)\b"
                      r"([A-Za-z_]\w*)\s*\([^;{}()]*\)\s*)\{")

    for m in head.finditer(text):
        if m.start(1) < i or m.group(2) in ("if", "while", "for", "switch"):
            continue

        depth, j = 0, m.end() - 1

        while j < len(text):
            if text[j] == "{":
                depth += 1
            elif text[j] == "}":
                depth -= 1

                if depth == 0:
                    break

            j += 1

        found[m.group(2)] = (m.start(1), j + 1)
        i = j + 1

    return found


def needed(entry, text, spans):
    order, todo = [], [entry]

    while todo:
        name = todo.pop()

        if name in order:
            continue

        order.append(name)
        body = text[spans[name][0]:spans[name][1]]

        for other in re.findall(r"\b([A-Za-z_]\w*)\s*\(", body):
            if other in spans and other != "main":
                todo.append(other)

    return order


PIN_CALLS = ("drive", "release", "sample", "wait_high", "wait_low",
             "wait_rise", "wait_fall", "pulse", "width", "high", "low",
             "toggle", "input")


def call_args(body, name):
    """Argument lists of every call to name in a piece of C."""
    found = []

    for m in re.finditer(r"\b%s\s*\(" % re.escape(name), body):
        depth, i, args, cur = 1, m.end(), [], ""

        while i < len(body) and depth:
            ch = body[i]

            if ch == "(":
                depth += 1
            elif ch == ")":
                depth -= 1

            if depth == 0:
                break

            if ch == "," and depth == 1:
                args.append(cur.strip())
                cur = ""
            else:
                cur += ch

            i += 1

        args.append(cur.strip())
        found.append(args)

    return found


def params_of(name, text, spans):
    head = text[spans[name][0]:text.index("{", spans[name][0])]
    inside = head[head.index("(") + 1:head.rindex(")")].strip()

    if inside in ("", "void"):
        return []

    return [re.findall(r"[A-Za-z_]\w*", part)[-1]
            for part in inside.split(",")]


def pin_params(name, text, spans):
    """Which parameters of a function end up naming a pin."""
    names = [n for n in spans if n != "main"]
    params = {n: params_of(n, text, spans) for n in names}
    bodies = {}
    found = {n: set() for n in names}

    for n in names:
        body = text[spans[n][0]:spans[n][1]]
        bodies[n] = body[body.index("{"):]

        for call in PIN_CALLS:
            for args in call_args(bodies[n], call):
                if args and args[0] in params[n]:
                    found[n].add(params[n].index(args[0]))

    changed = True

    while changed:
        changed = False

        for n in names:
            for other in names:
                if other == n or not found[other]:
                    continue

                for args in call_args(bodies[n], other):
                    for k in found[other]:
                        if k >= len(args) or args[k] not in params[n]:
                            continue

                        at = params[n].index(args[k])

                        if at not in found[n]:
                            found[n].add(at)
                            changed = True

    return found[name]


def pins_used(names, text, spans, defines):
    mask = 0

    for name in names:
        body = text[spans[name][0]:spans[name][1]]

        for call in PIN_CALLS:
            for args in call_args(body, call):
                arg = defines.get(args[0], args[0]) if args else ""

                if number(arg) is not None and 0 <= number(arg) < 32:
                    mask |= 1 << number(arg)

    return mask


def shared_vars(text):
    found = []

    for m in re.finditer(r"\bBIO_SHARED\s*\(\s*([^,()]+?)\s*,\s*([A-Za-z_]\w*)"
                         r"\s*(\[[^\]]*\])?\s*\)", text):
        found.append((m.group(1), m.group(2), m.group(3) or ""))

    return found


def shared_text(shared, for_core):
    if not shared:
        return []

    out = ["#define BIO_HAS_SHARED 1", "", "struct bio_shared_vars {"]
    out += ["    volatile %s %s%s;" % v for v in shared]
    out += ["};", ""]

    if for_core:
        out.append("static struct bio_shared_vars *bio_shared_ptr;")
        out += ["#define %s (bio_shared_ptr->%s)" % (v[1], v[1])
                for v in shared]
    else:
        out += ["static union {",
                "    struct bio_shared_vars vars;",
                "    uint8_t page[4096];",
                "} bio_shared_block __attribute__((aligned(4096)));",
                "",
                "_Static_assert(sizeof(bio_shared_block) == 4096,",
                "               \"shared variables must fit one page\");",
                ""]
        out += ["#define %s (bio_shared_block.vars.%s)" % (v[1], v[1])
                for v in shared]

    return out + [""]


def fifo_plan(jobs, text, spans, shared):
    """Gives each core function that calls put a FIFO of its own to answer on.

    There are four FIFOs. A core takes its arguments and the words for
    get() on the FIFO with its own number. Its answers used to go to the
    FIFO two further on whatever else was running, which is the FIFO
    another core listens to when cores 0 and 2 or cores 1 and 3 run
    together. Here a function keeps that FIFO when nothing listens on it,
    and is moved to a free one when something does. Returns {core: fifo}
    for the functions that call put."""
    listening, wants, plan = set(), [], {}

    for entry, core in jobs:
        if entry not in spans:
            # A program from the bio folder keeps the FIFOs it was written for.
            listening.add(core)
            plan[core] = (core + 2) & 3
            continue

        body = "\n".join(text[spans[n][0]:spans[n][1]]
                         for n in needed(entry, text, spans))

        if shared or params_of(entry, text, spans) or \
                re.search(r"\bget\s*\(", body):
            listening.add(core)

        if re.search(r"\bput\s*\(", body):
            wants.append((entry, core))

    used = set(plan.values())

    for entry, core in list(wants):
        usual = (core + 2) & 3

        if usual not in listening and usual not in used:
            plan[core] = usual
            used.add(usual)
            wants.remove((entry, core))

    for entry, core in wants:
        free = [f for f in range(4) if f not in listening and f not in used]

        if not free:
            raise BuildError("%s on core %d has no FIFO left to put on. The "
                             "four FIFOs are shared by all the cores, so "
                             "hand its answers over in a shared variable"
                             % (entry, core))

        plan[core] = free[0]
        used.add(free[0])

    return plan


def core_jobs(path, jobs, opt, shared, out_fifos=None):
    """Builds each (function, core) job from the C file at path."""
    raw_text = open(path, encoding="utf-8", errors="replace").read()
    text = strip_comments(raw_text)
    spans = functions_in(text)
    folder = os.path.dirname(os.path.abspath(path))
    base = os.path.basename(path)
    macros = re.findall(r"^[ \t]*#[ \t]*define[ \t]+.*(?:\\\n.*)*", text,
                        flags=re.M)
    defines = dict(re.findall(r"^[ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+"
                              r"(\w+)[ \t]*$", text, flags=re.M))
    built = []

    for entry, core in jobs:
        pins, arg_pins = 0, 0

        if entry in spans:
            names = needed(entry, text, spans)
            params = params_of(entry, text, spans)
            unit = ["#define BIO_CORE_BUILD 1",
                    "#define BIO_CORE_NUMBER %d" % core]

            if out_fifos and core in out_fifos:
                unit.append("#define BIO_PUT_FIFO %d" % out_fifos[core])

            unit += ['#include "biorun.h"'] + shared_text(shared, True) + macros

            for name in reversed(names):
                head = text[spans[name][0]:text.index("{", spans[name][0])]
                unit.append(head.strip() + ";")

            for name in reversed(names):
                unit.append(text[spans[name][0]:spans[name][1]])

            unit.append("void main(void)\n{")

            if shared:
                unit.append("    bio_shared_ptr = (struct bio_shared_vars *)"
                            "fifo_read(BIO_CORE_NUMBER);")

            for i in range(len(params)):
                unit.append("    uint32_t bio_arg%d = "
                            "fifo_read(BIO_CORE_NUMBER);" % i)

            unit.append("    %s(%s);" % (entry, ", ".join(
                "bio_arg%d" % i for i in range(len(params)))))
            unit.append("\n    for (;;) {\n    }\n}\n")

            words, listing, notes = build(path, opt, False,
                                          "\n".join(unit) + "\n")
            pins = pins_used(names, text, spans, defines)

            for k in pin_params(entry, text, spans):
                arg_pins |= 1 << k
        else:
            src = None

            for ext in (".s", ".c"):
                candidate = os.path.join(folder, "bio", entry + ext)

                if os.path.exists(candidate):
                    src = candidate

            if src is None:
                raise BuildError("%s is not a function in %s and has no "
                                 "file in the bio folder" % (entry, base))

            source = None

            if src.endswith(".c"):
                source = '#define BIO_CORE_NUMBER %d\n#include "%s"\n' % (
                    core, src.replace("\\", "/"))

            words, listing, notes = build(src, opt, False, source)

        built.append((entry, core, words, listing, notes, pins, arg_pins))

    return built


def job_report(built):
    return ["%s on core %d: %d words, %d of %d bytes, %d rewritten"
            % (entry, core, len(words), 4 * len(words), CORE_BYTES,
               len(notes))
            for entry, core, words, listing, notes, pins, arg_pins in built]


def build_cores(path, opt, outdir):
    """Builds everything a main CPU program hands to bio_run."""
    raw_text = open(path, encoding="utf-8", errors="replace").read()
    text = strip_comments(raw_text)
    defines = dict(re.findall(r"^[ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+"
                              r"(\w+)[ \t]*$", text, flags=re.M))
    shared = shared_vars(text)
    jobs = []

    for m in re.finditer(r"\bbio_run(?:_every)?\s*\(\s*([A-Za-z_]\w*)\s*,"
                         r"\s*(\w+)", text):
        name, core = m.group(1), defines.get(m.group(2), m.group(2))

        if core not in ("0", "1", "2", "3"):
            raise BuildError("bio_run(%s, %s): the core must be 0, 1, 2 "
                             "or 3 written out" % (name, m.group(2)))

        if (name, int(core)) not in jobs:
            jobs.append((name, int(core)))

    base = os.path.basename(path)
    out = ["/*",
           " * bio_cores.h: BIO core programs built from %s by bioc.py" % base,
           " */",
           "",
           "#ifndef BIO_CORES_H",
           "#define BIO_CORES_H",
           "",
           "#include <stdint.h>",
           ""]
    out += shared_text(shared, False)
    plan = fifo_plan(jobs, text, functions_in(text), shared)
    fifos = [plan.get(core, (core + 2) & 3) for core in range(4)]

    if fifos != [2, 3, 0, 1]:
        out += ["/* The FIFO each core answers on, a hex digit for each core. */",
                "#define BIO_OUT_FIFOS 0x%d%d%d%du" % tuple(reversed(fifos)),
                ""]

    built = core_jobs(path, jobs, opt, shared, plan)

    for entry, core, words, listing, notes, pins, arg_pins in built:
        label = "%s_c%d" % (entry, core)

        out.append("static const uint32_t bio_%s_pins = 0x%08Xu;"
                   % (label, pins))
        out.append("static const uint32_t bio_%s_arg_pins = 0x%Xu;"
                   % (label, arg_pins))
        out.append("")
        out.append("static const uint32_t bio_%s[] = {" % label)
        out += ["    0x%08X,  /* %03X: %s */" % (w, 4 * i,
                                                 listing.get(4 * i, "data"))
                for i, w in enumerate(words)]
        out += ["};", ""]

    out += ["#endif", ""]

    with open(os.path.join(outdir, "bio_cores.h"), "w", newline="\n") as f:
        f.write("\n".join(out))

    for name in ("biorun.h", "biocore.h"):
        target = os.path.join(outdir, name)

        if os.path.abspath(target) != os.path.join(HERE, name):
            with open(os.path.join(HERE, name)) as src, \
                    open(target, "w", newline="\n") as dst:
                dst.write(src.read())

    return job_report(built)


C_WORDS = set("""auto break case char const continue default do double else
enum extern float for goto if inline int long register restrict return short
signed sizeof static struct switch typedef union unsigned void volatile while
main uint32_t int32_t uint8_t""".split())

# name: (arguments, gives a value, C text)
PY_WORDS = {
    "tick": (0, 0, "tick"), "mark": (0, 1, "mark"),
    "since": (1, 1, "since"), "until": (2, 0, "until"),
    "wait_clocks": (1, 0, "wait_clocks"), "drive": (2, 0, "drive"),
    "release": (1, 0, "release"), "sample": (1, 1, "sample"),
    "wait_high": (1, 0, "wait_high"), "wait_low": (1, 0, "wait_low"),
    "wait_rise": (1, 0, "wait_rise"), "wait_fall": (1, 0, "wait_fall"),
    "pulse": (2, 0, "pulse"), "width": (2, 1, "width"),
    "get": (0, 1, "get"), "put": (1, 0, "put"),
    "notify": (1, 0, "notify"), "wait_for": (1, 0, "wait_for"),
    "send": (2, 0, "send"), "receive": (1, 1, "receive"),
    "high": (1, 0, "high"), "low": (1, 0, "low"),
    "toggle": (1, 0, "toggle"), "input": (1, 1, "input"),
    "pause": (1, 0, "pause"), "pause_us": (1, 0, "pause_us"),
    "fifo_read": (1, 1, "fifo_read"), "fifo_write": (2, 0, "fifo_write"),
    "wait_quantum": (0, 0, "wait_quantum"),
    "pins_read": (0, 1, "pins_read"), "pins_write": (1, 0, "pins_write"),
    "pins_high": (1, 0, "pins_high"), "pins_low": (1, 0, "pins_low"),
    "pins_output": (1, 0, "pins_output"),
    "pins_input": (1, 0, "pins_input"), "pins_mask": (1, 0, "pins_mask"),
    "event_mask": (1, 0, "event_mask"), "event_set": (1, 0, "event_set"),
    "event_clear": (1, 0, "event_clear"),
    "event_read": (0, 1, "event_read"),
    "clock_count": (0, 1, "clock_count"),
    "wait_clock": (1, 0, "wait_clock"), "core_id": (0, 1, "core_id"),
    "us": (1, 1, "BIO_US"), "ms": (1, 1, "BIO_MS"),
    "peek": (1, 1, "bio_peek"), "poke": (2, 0, "bio_poke"),
}

PY_BINOPS = {
    ast.Add: "+", ast.Sub: "-", ast.Mult: "*", ast.FloorDiv: "/",
    ast.Mod: "%", ast.BitAnd: "&", ast.BitOr: "|", ast.BitXor: "^",
    ast.LShift: "<<", ast.RShift: ">>",
}

PY_COMPARE = {
    ast.Eq: "==", ast.NotEq: "!=", ast.Lt: "<", ast.LtE: "<=",
    ast.Gt: ">", ast.GtE: ">=",
}

PY_FOLD = {
    ast.Add: lambda a, b: a + b, ast.Sub: lambda a, b: a - b,
    ast.Mult: lambda a, b: a * b, ast.BitAnd: lambda a, b: a & b,
    ast.BitOr: lambda a, b: a | b, ast.BitXor: lambda a, b: a ^ b,
    ast.LShift: lambda a, b: a << b, ast.RShift: lambda a, b: a >> b,
    ast.FloorDiv: lambda a, b: a // b, ast.Mod: lambda a, b: a % b,
}

WORD = 0xFFFFFFFF

PY_PEEK = """
#define bio_peek(a)     (*(volatile uint32_t *)(a))
#define bio_poke(a, v)  (*(volatile uint32_t *)(a) = (v))
"""


class PyProgram:
    """The core functions, numbers, tables and shared memory of a code.py."""

    def __init__(self, path):
        self.path = path
        self.base = os.path.basename(path)
        source = open(path, encoding="utf-8", errors="replace").read()

        try:
            self.tree = ast.parse(source)
        except SyntaxError as e:
            raise BuildError("%s line %s: %s" % (self.base, e.lineno, e.msg))

        self.alias = "biorun"
        self.functions = {}
        self.numbers = {}
        self.tables = {}
        self.shared = []
        self.jobs = []

        for node in self.tree.body:
            if isinstance(node, ast.Import):
                for a in node.names:
                    if a.name == "biorun":
                        self.alias = a.asname or "biorun"

        for node in self.tree.body:
            if isinstance(node, ast.FunctionDef):
                self.functions[node.name] = node
            elif isinstance(node, ast.Assign) and len(node.targets) == 1 \
                    and isinstance(node.targets[0], ast.Name):
                self.top_assign(node.targets[0].id, node.value)

        for node in ast.walk(self.tree):
            if isinstance(node, ast.Call) and self.is_run(node.func):
                self.add_job(node)

    def fail(self, node, text):
        raise BuildError("%s line %d: %s" % (self.base, node.lineno, text))

    def is_alias(self, node, names):
        return isinstance(node, ast.Attribute) and node.attr in names \
            and isinstance(node.value, ast.Name) \
            and node.value.id == self.alias

    def is_run(self, node):
        return self.is_alias(node, ("run", "run_every"))

    def top_assign(self, name, value):
        if isinstance(value, ast.Call) and self.is_alias(value.func,
                                                         ("Shared",)):
            self.shared.append(name)
            return

        if isinstance(value, (ast.Tuple, ast.List)):
            items = [self.fold(e, {}) for e in value.elts]

            if items and all(v is not None for v in items):
                self.tables[name] = [v & 0xFFFFFFFF for v in items]

            return

        got = self.fold(value, {})

        if got is not None:
            self.numbers[name] = got

    def add_job(self, call):
        if len(call.args) < 2 or not isinstance(call.args[0], ast.Name):
            self.fail(call, "run needs a function name and a core number")

        name = call.args[0].id
        core = self.fold(call.args[1], {})

        if core not in (0, 1, 2, 3):
            self.fail(call, "the core must be 0, 1, 2 or 3 written out, "
                      "or a name set to one of them at the top")

        if (name, core) not in self.jobs:
            self.jobs.append((name, core))

    def fold(self, node, local):
        """The value of an expression made only of numbers, or None."""
        if isinstance(node, ast.Constant):
            if isinstance(node.value, bool):
                return int(node.value)

            return node.value & WORD if isinstance(node.value, int) else None

        if isinstance(node, ast.Name):
            if node.id in local:
                return None

            return self.numbers.get(node.id)

        if self.is_alias(node, ("FCLK_HZ",)):
            return 700000000

        if isinstance(node, ast.UnaryOp):
            v = self.fold(node.operand, local)

            if v is None:
                return None

            if isinstance(node.op, ast.USub):
                return -v & WORD

            if isinstance(node.op, ast.Invert):
                return ~v & WORD

            if isinstance(node.op, ast.Not):
                return int(not v)

            return v

        if isinstance(node, ast.BinOp) and type(node.op) in PY_FOLD:
            a = self.fold(node.left, local)
            b = self.fold(node.right, local)

            if a is None or b is None:
                return None

            if isinstance(node.op, (ast.FloorDiv, ast.Mod)) and b == 0:
                self.fail(node, "division by zero")

            if isinstance(node.op, (ast.LShift, ast.RShift)) \
                    and not 0 <= b < 32:
                self.fail(node, "a shift on a core is by 0 to 31")

            return PY_FOLD[type(node.op)](a, b) & WORD

        if isinstance(node, ast.Call):
            word = self.word_of(node.func)

            if word in ("us", "ms") and len(node.args) == 1:
                v = self.fold(node.args[0], local)

                if v is not None:
                    return v * (700 if word == "us" else 700000) & WORD

        return None

    def word_of(self, func):
        if isinstance(func, ast.Name):
            return func.id

        if self.is_alias(func, ("us", "ms")):
            return func.attr

        return None

    # One function to C

    def expr(self, node, f):
        got = self.fold(node, f["local"])

        if got is not None:
            return str(got) if got < 0x80000000 else "0x%Xu" % got

        if isinstance(node, ast.Name):
            if node.id in f["arrays"]:
                self.fail(node, "%s needs an index, as in %s[0]"
                          % (node.id, node.id))

            if node.id in f["local"]:
                return node.id

            if node.id in self.tables or node.id in self.shared:
                self.fail(node, "%s needs an index, as in %s[0]"
                          % (node.id, node.id))

            self.fail(node, "%s is not a number a core can see" % node.id)

        if isinstance(node, ast.BinOp):
            if type(node.op) not in PY_BINOPS:
                hint = ", use // to divide" \
                    if isinstance(node.op, ast.Div) else ""
                self.fail(node, "this operator is not available on a core"
                          + hint)

            return "((uint32_t)(%s) %s (uint32_t)(%s))" % (
                self.expr(node.left, f), PY_BINOPS[type(node.op)],
                self.expr(node.right, f))

        if isinstance(node, ast.UnaryOp):
            inner = self.expr(node.operand, f)

            if isinstance(node.op, ast.USub):
                return "(0u - (uint32_t)(%s))" % inner

            if isinstance(node.op, ast.Invert):
                return "(~(uint32_t)(%s))" % inner

            if isinstance(node.op, ast.Not):
                return "(!(%s))" % inner

            return inner

        if isinstance(node, ast.BoolOp):
            text = self.expr(node.values[-1], f)

            for value in reversed(node.values[:-1]):
                f["temps"] += 1
                t = "bioc_t%d" % f["temps"]
                pick = "%s ? (uint32_t)(%s) : %s" if isinstance(
                    node.op, ast.And) else "%s ? %s : (uint32_t)(%s)"
                pick = pick % ((t, text, t) if isinstance(node.op, ast.And)
                               else (t, t, text))
                text = "({ uint32_t %s = %s; %s; })" % (
                    t, self.expr(value, f), pick)

            return text

        if isinstance(node, ast.Compare):
            for op in node.ops:
                if type(op) not in PY_COMPARE:
                    self.fail(node, "this comparison is not available "
                              "on a core")

            if len(node.ops) == 1:
                return "((uint32_t)(%s) %s (uint32_t)(%s))" % (
                    self.expr(node.left, f), PY_COMPARE[type(node.ops[0])],
                    self.expr(node.comparators[0], f))

            # a < b < c works b out once and stops early, as Python does
            names = []

            for _ in range(len(node.ops) + 1):
                f["temps"] += 1
                names.append("bioc_t%d" % f["temps"])

            text = "1"

            for i in reversed(range(len(node.ops))):
                text = "({ uint32_t %s = %s; (%s %s %s) && %s; })" % (
                    names[i + 1], self.expr(node.comparators[i], f),
                    names[i], PY_COMPARE[type(node.ops[i])], names[i + 1],
                    text)

            return "({ uint32_t %s = %s; %s; })" % (
                names[0], self.expr(node.left, f), text)

        if isinstance(node, ast.IfExp):
            return "((%s) ? (uint32_t)(%s) : (uint32_t)(%s))" % (
                self.expr(node.test, f), self.expr(node.body, f),
                self.expr(node.orelse, f))

        if isinstance(node, ast.Subscript):
            return self.index(node, f)

        if isinstance(node, ast.Call):
            return self.call(node, f, True)

        self.fail(node, "this is not available on a core, which works in "
                  "whole 32 bit numbers")

    def list_size(self, node, value, f):
        """How many numbers a list on the right of = holds, or None."""
        if isinstance(value, ast.List):
            return len(value.elts) or None

        if isinstance(value, ast.BinOp) and isinstance(value.op, ast.Mult) \
                and isinstance(value.left, ast.List) \
                and len(value.left.elts) == 1:
            count = self.fold(value.right, f["local"] if f else {})

            if count is None or not 1 <= count <= 512:
                self.fail(node, "the length of a list on a core is a "
                          "number from 1 to 512")

            return count

        return None

    def index(self, node, f):
        if not isinstance(node.value, ast.Name):
            self.fail(node, "only a list, a table or shared memory takes "
                      "an index")

        name = node.value.id

        if name in f["arrays"]:
            pass
        elif name in f["local"] or (name not in self.tables
                                    and name not in self.shared):
            self.fail(node, "%s is not a list, a table or shared memory"
                      % name)
        elif name in self.tables:
            f["tables"].add(name)
        else:
            f["shared"].add(name)

        if isinstance(node.slice, ast.Slice):
            self.fail(node, "slices are not available on a core")

        return "%s[%s]" % (name, self.expr(node.slice, f))

    def call(self, node, f, want_value):
        name = self.word_of(node.func)

        if name is None:
            self.fail(node, "a core can call its own words and the other "
                      "core functions of this file")

        if node.keywords:
            self.fail(node, "name=value arguments are not available "
                      "on a core")

        args = [self.expr(a, f) for a in node.args]

        if name in self.functions and name not in f["local"]:
            target = self.functions[name]

            if len(args) != len(target.args.args):
                self.fail(node, "%s takes %d arguments"
                          % (name, len(target.args.args)))

            if want_value and not self.gives_value(target):
                self.fail(node, "%s gives no value" % name)

            f["calls"].add(name)

            return "%s(%s)" % (name, ", ".join(args))

        if name not in PY_WORDS:
            self.fail(node, "%s is not something a core can call" % name)

        count, gives, c_name = PY_WORDS[name]

        if len(args) != count:
            self.fail(node, "%s takes %d arguments" % (name, count))

        if want_value and not gives:
            self.fail(node, "%s gives no value" % name)

        if name in ("peek", "poke"):
            f["peek"] = True

        return "%s(%s)" % (c_name, ", ".join(args))

    def gives_value(self, fn):
        return any(isinstance(n, ast.Return) and n.value is not None
                   for n in ast.walk(fn))

    def block(self, body, f, depth):
        out, pad = [], "    " * depth

        for node in body:
            if isinstance(node, ast.Expr):
                if isinstance(node.value, ast.Constant):
                    continue

                if not isinstance(node.value, ast.Call):
                    self.fail(node, "this line does nothing on a core")

                out.append(pad + self.call(node.value, f, False) + ";")
            elif isinstance(node, (ast.Assign, ast.AnnAssign,
                                   ast.AugAssign)):
                out.append(pad + self.assign(node, f) + ";")
            elif isinstance(node, ast.While):
                if node.orelse:
                    self.fail(node, "while with else is not available "
                              "on a core")

                out.append(pad + "while (%s) {" % self.expr(node.test, f))
                out += self.block(node.body, f, depth + 1)
                out.append(pad + "}")
            elif isinstance(node, ast.For):
                out += self.loop(node, f, depth)
            elif isinstance(node, ast.If):
                out += self.branch(node, f, depth)
            elif isinstance(node, ast.Break):
                out.append(pad + "break;")
            elif isinstance(node, ast.Continue):
                out.append(pad + "continue;")
            elif isinstance(node, ast.Pass):
                out.append(pad + ";")
            elif isinstance(node, ast.Return):
                if node.value is None:
                    out.append(pad + ("return 0;" if f["value"]
                                      else "return;"))
                else:
                    out.append(pad + "return %s;" % self.expr(node.value, f))
            else:
                self.fail(node, "this statement is not available on a core")

        return out

    def branch(self, node, f, depth):
        pad = "    " * depth
        out = [pad + "if (%s) {" % self.expr(node.test, f)]
        out += self.block(node.body, f, depth + 1)

        while len(node.orelse) == 1 and isinstance(node.orelse[0], ast.If):
            node = node.orelse[0]
            out.append(pad + "} else if (%s) {" % self.expr(node.test, f))
            out += self.block(node.body, f, depth + 1)

        if node.orelse:
            out.append(pad + "} else {")
            out += self.block(node.orelse, f, depth + 1)

        out.append(pad + "}")

        return out

    def assign(self, node, f):
        if isinstance(node, ast.Assign):
            if len(node.targets) != 1:
                self.fail(node, "one name on the left of = on a core")

            target, value = node.targets[0], node.value
        else:
            target, value = node.target, node.value

            if value is None:
                self.fail(node, "give the name a value")

        if isinstance(target, ast.Name) and target.id in f["arrays"]:
            return self.fill(node, target.id, value, f)

        if isinstance(target, ast.Name):
            left = target.id
        elif isinstance(target, ast.Subscript):
            left = self.index(target, f)

            if left.split("[")[0] in self.tables:
                self.fail(node, "a table cannot be changed on a core")
        else:
            self.fail(node, "one name on the left of = on a core")

        if isinstance(node, ast.AugAssign):
            if type(node.op) not in PY_BINOPS:
                self.fail(node, "this operator is not available on a core")

            return "%s = (uint32_t)(%s) %s (uint32_t)(%s)" % (
                left, left, PY_BINOPS[type(node.op)], self.expr(value, f))

        return "%s = %s" % (left, self.expr(value, f))

    def fill(self, node, name, value, f):
        """A list given its numbers, one element at a time."""
        if isinstance(node, ast.AugAssign) \
                or self.list_size(node, value, f) != f["arrays"][name]:
            self.fail(node, "%s is a list of %d numbers and stays one"
                      % (name, f["arrays"][name]))

        if isinstance(value, ast.List):
            return "; ".join("%s[%d] = %s" % (name, i, self.expr(e, f))
                             for i, e in enumerate(value.elts))

        f["loops"] += 1
        i = "bioc_end%d" % f["loops"]
        f["limits"].append(i)

        return "for (%s = 0; %s < %d; %s++) %s[%s] = %s" % (
            i, i, f["arrays"][name], i, name, i,
            self.expr(value.left.elts[0], f))

    def loop(self, node, f, depth):
        pad = "    " * depth

        if node.orelse or not isinstance(node.target, ast.Name) \
                or not isinstance(node.iter, ast.Call) \
                or not isinstance(node.iter.func, ast.Name) \
                or node.iter.func.id != "range" \
                or not 1 <= len(node.iter.args) <= 3:
            self.fail(node, "on a core, for goes over range(...) only")

        args = node.iter.args
        start = self.expr(args[0], f) if len(args) > 1 else "0"
        end = self.expr(args[-1] if len(args) < 3 else args[1], f)
        step = 1

        if len(args) == 3:
            step = self.fold(args[2], f["local"])

            if step is None or step < 1:
                self.fail(node, "the step of range must be a number "
                          "above zero")

        i = node.target.id
        f["loops"] += 1
        limit = "bioc_end%d" % f["loops"]
        f["limits"].append(limit)
        out = [pad + "%s = %s;" % (limit, end),
               pad + "for (%s = %s; %s < %s; %s += %d) {"
               % (i, start, i, limit, i, step)]
        out += self.block(node.body, f, depth + 1)
        out.append(pad + "}")

        return out

    def function(self, name):
        """The C text of one function and what it reaches."""
        fn = self.functions[name]
        a = fn.args

        if a.vararg or a.kwarg or a.kwonlyargs or a.defaults \
                or fn.decorator_list:
            self.fail(fn, "a core function takes plain arguments only")

        params = [p.arg for p in a.args]
        local = set(params)

        for node in ast.walk(fn):
            if isinstance(node, (ast.FunctionDef, ast.Lambda)) \
                    and node is not fn:
                self.fail(node, "a function inside a core function is "
                          "not available")

            if isinstance(node, (ast.Global, ast.Nonlocal)):
                self.fail(node, "a core has no globals, use shared memory")

            if isinstance(node, ast.Name) and isinstance(node.ctx, ast.Store):
                local.add(node.id)

        for n in sorted(local) + [name]:
            if n in C_WORDS or n in PY_WORDS or n.startswith("bio"):
                self.fail(fn, "the name %s is taken, pick another" % n)

        arrays = {}

        for node in ast.walk(fn):
            if isinstance(node, ast.Assign) and len(node.targets) == 1 \
                    and isinstance(node.targets[0], ast.Name):
                size = self.list_size(node, node.value, None)

                if size:
                    arrays.setdefault(node.targets[0].id, size)

        for n in arrays:
            if n in params:
                self.fail(fn, "%s is an argument and cannot become a list"
                          % n)

        f = {"local": local, "arrays": arrays, "calls": set(),
             "tables": set(),
             "shared": set(), "loops": 0, "limits": [], "peek": False,
             "temps": 0,
             "value": self.gives_value(fn)}
        body = self.block(fn.body, f, 1)
        kind = "uint32_t" if f["value"] else "void"
        head = "%s %s(%s)" % (kind, name, ", ".join(
            "uint32_t " + p for p in params) or "void")
        names = sorted(local - set(params) - set(arrays)) + f["limits"]
        text = [head, "{"]

        for n in sorted(arrays):
            text.append("    uint32_t %s[%d];" % (n, arrays[n]))

        if names:
            text.append("    uint32_t " + ", ".join(
                n + " = 0" for n in names) + ";")
            text.append("")

        text += body

        if f["value"]:
            text.append("    return 0;")

        text.append("}")
        f["head"] = head
        f["text"] = "\n".join(text)
        f["params"] = params

        return f

    def unit(self, entry, core):
        """The whole C file for one function on one core."""
        done, todo = {}, [entry]

        while todo:
            name = todo.pop()

            if name in done:
                continue

            done[name] = self.function(name)
            todo += sorted(done[name]["calls"])

        order = [entry] + sorted(n for n in done if n != entry)
        tables = sorted(set().union(*[done[n]["tables"] for n in done]))
        uses = [n for n in self.shared
                if any(n in done[x]["shared"] for x in done)]
        out = ["#define BIO_CORE_BUILD 1",
               "#define BIO_CORE_NUMBER %d" % core,
               '#include "biorun.h"', ""]

        if any(done[n]["peek"] for n in done):
            out.append(PY_PEEK)

        for t in tables:
            out.append("static const uint32_t %s[] = { %s };" % (
                t, ", ".join("0x%Xu" % v for v in self.tables[t])))

        for s in uses:
            out.append("static volatile uint32_t *%s;" % s)

        out.append("")
        out += [done[n]["head"] + ";" for n in reversed(order)]
        out.append("")
        functions = "\n\n".join(done[n]["text"] for n in reversed(order))
        out.append(functions)
        out.append("\nvoid main(void)\n{")

        for s in uses:
            out.append("    %s = (volatile uint32_t *)"
                       "fifo_read(BIO_CORE_NUMBER);" % s)

        params = done[entry]["params"]

        for i in range(len(params)):
            out.append("    uint32_t bio_arg%d = "
                       "fifo_read(BIO_CORE_NUMBER);" % i)

        out.append("    %s(%s);" % (entry, ", ".join(
            "bio_arg%d" % i for i in range(len(params)))))
        out.append("\n    for (;;) {\n    }\n}\n")

        return "\n".join(out), functions, order, \
            [self.shared.index(s) for s in uses]


def py_job(program, entry, core, opt):
    source, functions, order, uses = program.unit(entry, core)
    spans = functions_in(functions)
    words, listing, notes = build(program.path, opt, False, source)
    pins = pins_used(order, functions, spans, {})
    arg_pins = 0

    for k in pin_params(entry, functions, spans):
        arg_pins |= 1 << k

    return (entry, core, words, listing, notes, pins, arg_pins, uses,
            source)


def build_py_cores(path, opt, outdir, cores_file, keep_c=False):
    """Builds everything a CircuitPython program hands to biorun.run."""
    program = PyProgram(path)
    folder = os.path.dirname(os.path.abspath(path))
    c_path = cores_file or os.path.join(folder, "cores.c")
    base = os.path.basename(path)

    if not program.jobs:
        raise BuildError("no %s.run or %s.run_every call in %s"
                         % (program.alias, program.alias, base))

    built, others = [], []

    for entry, core in program.jobs:
        if entry in program.functions:
            built.append(py_job(program, entry, core, opt))
        else:
            others.append((entry, core))

    if others:
        if os.path.exists(c_path):
            c_text = strip_comments(open(c_path, encoding="utf-8",
                                         errors="replace").read())

            if shared_vars(c_text):
                raise BuildError("BIO_SHARED belongs to C programs, in "
                                 "CircuitPython use biorun.Shared")
        else:
            c_path = os.path.join(folder, "cores.c")

            for entry, core in others:
                if not any(os.path.exists(os.path.join(folder, "bio",
                                                       entry + e))
                           for e in (".s", ".c")):
                    raise BuildError("%s is not a function in %s, in "
                                     "cores.c or in the bio folder"
                                     % (entry, base))

        for job in core_jobs(c_path, others, opt, []):
            built.append(job + ((), None))

    out = ["# biocores.py: BIO core programs built from %s by bioc.py" % base,
           "",
           "import array",
           ""]
    names = []

    for job in built:
        if job[0] not in names:
            names.append(job[0])

    for name in names:
        out.append("%s = (\"%s\", {" % (name, name))

        for entry, core, words, listing, notes, pins, arg_pins, uses, src \
                in built:
            if entry != name:
                continue

            out.append("    %d: (array.array(\"I\", [" % core)

            for i in range(0, len(words), 6):
                out.append("        " + " ".join(
                    "0x%08X," % w for w in words[i:i + 6]))

            out.append("    ]), 0x%08X, 0x%X, (%s))," % (
                pins, arg_pins, "".join("%d, " % u for u in uses)))

        out += ["})", ""]

    os.makedirs(outdir, exist_ok=True)

    with open(os.path.join(outdir, "biocores.py"), "w", newline="\n") as f:
        f.write("\n".join(out))

    if keep_c:
        for job in built:
            if job[8]:
                with open(os.path.join(outdir, "%s_c%d.c" % (job[0], job[1])),
                          "w", newline="\n") as f:
                    f.write(job[8])

    target = os.path.join(outdir, "biorun.py")

    if os.path.abspath(target) != os.path.join(HERE, "biorun.py"):
        with open(os.path.join(HERE, "biorun.py")) as src, \
                open(target, "w", newline="\n") as dst:
            dst.write(src.read())

    return job_report([job[:7] for job in built])


def write_outputs(name, words, text, notes, source, outdir):
    os.makedirs(outdir, exist_ok=True)
    base = os.path.basename(source)
    used = 4 * len(words)

    def note(i):
        return text.get(4 * i, "data")

    h = ["/*",
         " * %s.h: BIO core program built from %s by bioc.py" % (name, base),
         " *",
         " * %d words, %d of %d bytes." % (len(words), used, CORE_BYTES),
         " */",
         "",
         "#ifndef %s_H" % name.upper(),
         "#define %s_H" % name.upper(),
         "",
         "#include <stdint.h>",
         "",
         "#define %s_WORDS %du" % (name.upper(), len(words)),
         "",
         "static const uint32_t %s[] = {" % name]
    h += ["    0x%08X,  /* %03X: %s */" % (w, 4 * i, note(i))
          for i, w in enumerate(words)]
    h += ["};", "", "#endif", ""]

    py = ["# %s.py: BIO core program built from %s by bioc.py" % (name, base),
          "#",
          "# %d words, %d of %d bytes." % (len(words), used, CORE_BYTES),
          "",
          "import array",
          "",
          "%s = array.array(\"I\", [" % name]

    for i in range(0, len(words), 6):
        row = ", ".join("0x%08X" % w for w in words[i:i + 6])
        py.append("    %s," % row)

    py += ["])", ""]

    lst = ["%s: %d words, %d of %d bytes" % (name, len(words), used,
                                              CORE_BYTES), ""]
    lst += ["%03X  %08X  %s" % (4 * i, w, note(i))
            for i, w in enumerate(words)]

    if notes:
        lst += ["", "Rewritten so the core does nothing unasked:"]
        lst += ["  " + n for n in notes]

    lst.append("")

    for ext, body in ((".h", h), (".py", py), (".lst", lst)):
        with open(os.path.join(outdir, name + ext), "w", newline="\n") as f:
            f.write("\n".join(body))

    return used


def main():
    ap = argparse.ArgumentParser(
        description="Build a BIO core program from C or assembly.")
    ap.add_argument("source", help="a .c or .s file, or a code.py that "
                    "calls biorun.run")
    ap.add_argument("--cores", help="the C file with the core functions "
                    "of a code.py, default cores.c beside it")
    ap.add_argument("-n", "--name", help="name of the array, default the "
                    "file name")
    ap.add_argument("-o", "--out", default=".", help="folder for the outputs")
    ap.add_argument("-O", dest="opt", default="s", choices=("s", "1", "2"),
                    help="optimisation for C, default s for size")
    ap.add_argument("--keep-c", action="store_true", help="for a code.py, "
                    "also write the C each core function became")
    ap.add_argument("--raw", action="store_true", help="skip the check and "
                    "the rewriting, to see what a core does with untouched "
                    "code")
    a = ap.parse_args()

    stem = os.path.splitext(os.path.basename(a.source))[0]
    name = a.name or "bio_" + re.sub(r"\W", "_", stem)
    whole = open(a.source, encoding="utf-8", errors="replace").read()

    if a.source.lower().endswith(".py"):
        outdir = os.path.dirname(os.path.abspath(a.source)) \
            if a.out == "." else a.out

        try:
            print("\n".join(build_py_cores(a.source, a.opt, outdir,
                                           a.cores, a.keep_c)))
        except BuildError as e:
            sys.exit("bioc: %s" % e)

        return

    if a.source.lower().endswith(".c") and re.search(r"\bbio_run(?:_every)?\s*\(",
                                                     strip_comments(whole)):
        outdir = os.path.dirname(os.path.abspath(a.source)) \
            if a.out == "." else a.out

        try:
            print("\n".join(build_cores(a.source, a.opt, outdir)))
        except BuildError as e:
            sys.exit("bioc: %s" % e)

        return

    try:
        words, text, notes = build(a.source, a.opt, a.raw)
    except BuildError as e:
        sys.exit("bioc: %s" % e)

    used = write_outputs(name, words, text, notes, a.source, a.out)

    print("%s: %d words, %d of %d bytes, %d rewritten"
          % (name, len(words), used, CORE_BYTES, len(notes)))


if __name__ == "__main__":
    main()
