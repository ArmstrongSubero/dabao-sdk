#!/usr/bin/env python3
"""
biotool.py: build, check and simulate BIO programs for the Baochip-1x

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage:
  python biotool.py build PROGRAM.s [--name NAME] [--out DIR] [--compress]
  python biotool.py check PROGRAM.s [--compress]
  python biotool.py sim   PROGRAM.s [--core N] [--frequency HZ | --divider N]
                          [--pins PB2,PC0] [--push FIFO=V,V,...] [--read 0,1]
                          [--ms MS] [--compress]
  python biotool.py regs

build writes NAME.h for C and NAME.py for the CircuitPython baobio module.
sim needs baoemu beside the SDK. Pass --sdk DIR or set DABAO_SDK when
running outside the SDK folder.
"""

import argparse
import os
import re
import shutil
import statistics
import struct
import subprocess
import sys
import tempfile

FCLK_HZ = 700000000
ACLK_HZ = 350000000
IMEM_WORDS = 1024

BIO_REGS = [
    ("fifo0", 16, "FIFO 0. A read waits for a word, a write waits for room"),
    ("fifo1", 17, "FIFO 1"),
    ("fifo2", 18, "FIFO 2"),
    ("fifo3", 19, "FIFO 3"),
    ("quantum", 20, "write anything to wait for the next quantum tick"),
    ("pins", 21, "write drives the masked pins, read gives the pin levels"),
    ("pin_set", 22, "a 1 sets that pin high, under the mask"),
    ("pin_clr", 23, "a 0 clears that pin low, under the mask"),
    ("dir_out", 24, "a 1 makes that pin an output, under the mask"),
    ("dir_in", 25, "a 1 makes that pin an input, under the mask"),
    ("pin_mask", 26, "the mask for the five pin registers above"),
    ("ev_mask", 27, "which event bits ev_wait wakes on"),
    ("ev_set", 28, "a 1 sets that event bit"),
    ("ev_clr", 29, "a 1 clears that event bit"),
    ("ev_wait", 30, "read waits until a masked event bit is set"),
    ("core_id", 31, "core number in bits 31:30, clock count below"),
]

ALIASES = {name: "x%d" % num for name, num, _ in BIO_REGS}

# ABI names that land on BIO registers. A program that uses one of these
# as a plain register gets a FIFO, a pin or an event instead.
ABI_TRAPS = {"a6": 16, "a7": 17, "s2": 18, "s3": 19, "s4": 20, "s5": 21,
             "s6": 22, "s7": 23, "s8": 24, "s9": 25, "s10": 26, "s11": 27,
             "t3": 28, "t4": 29, "t5": 30, "t6": 31}


class ToolError(Exception):
    pass


def find_sdk(given):
    here = os.path.dirname(os.path.abspath(__file__))
    places = [given, os.environ.get("DABAO_SDK"), os.getcwd(), here,
              os.path.join(here, ".."), os.path.join(here, "..", "dabao-sdk-main"),
              os.path.join(os.getcwd(), "dabao-sdk-main")]
    for p in places:
        if p and os.path.isfile(os.path.join(p, "bao_flash.sh")):
            return os.path.abspath(p)
    return None


def find_binutil(name, sdk):
    exe = ".exe" if os.name == "nt" else ""
    prefixes = ("riscv-none-elf-", "riscv64-unknown-elf-", "riscv32-unknown-elf-")
    for prefix in prefixes:
        found = shutil.which(prefix + name)
        if found:
            return found
    if sdk:
        for entry in sorted(os.listdir(sdk), reverse=True):
            if not entry.startswith("xpack-riscv-none-elf-gcc"):
                continue
            for sub in ("bin", os.path.join(entry, "bin")):
                path = os.path.join(sdk, entry, sub, "riscv-none-elf-" + name + exe)
                if os.path.isfile(path):
                    return path
    raise ToolError("RISC-V %s not found. Put the SDK toolchain on PATH or pass --sdk" % name)


def strip_comment(line):
    for mark in ("#", "//", ";"):
        cut = line.find(mark)
        if cut >= 0:
            line = line[:cut]
    return line


def apply_aliases(source):
    out = []
    pattern = re.compile(r"\b(" + "|".join(ALIASES) + r")\b")
    for line in source.splitlines():
        code = strip_comment(line)
        out.append(pattern.sub(lambda m: ALIASES[m.group(1)], code))
    return "\n".join(out) + "\n"


def abi_warnings(source):
    notes = []
    pattern = re.compile(r"\b(" + "|".join(ABI_TRAPS) + r")\b")
    for number, line in enumerate(source.splitlines(), 1):
        code = strip_comment(line)
        if code.strip().endswith(":"):
            continue
        for m in pattern.finditer(code):
            name = m.group(1)
            notes.append("line %d: %s is x%d, a BIO register, not a plain one"
                         % (number, name, ABI_TRAPS[name]))
    return notes


def assemble(source, compress, sdk):
    """Return a list of (address, size, word, text), one per instruction."""
    asm = find_binutil("as", sdk)
    objdump = find_binutil("objdump", sdk)
    tmp = tempfile.mkdtemp(prefix="biotool_")
    try:
        s_path = os.path.join(tmp, "p.s")
        o_path = os.path.join(tmp, "p.o")
        option = ".option rvc\n" if compress else ".option norvc\n"
        with open(s_path, "w") as f:
            f.write(".option norelax\n" + option + ".text\n" + apply_aliases(source))
        done = subprocess.run([asm, "-march=rv32imc", "-mabi=ilp32", "-o", o_path, s_path],
                              capture_output=True, text=True)
        if done.returncode:
            lines = [l for l in done.stderr.splitlines() if "Assembler messages" not in l]
            text = "\n".join(lines).replace(s_path + ":", "line ")
            raise ToolError("assembler said\n" + fix_line_numbers(text))
        undefined = subprocess.run([find_binutil("nm", sdk), "-u", o_path],
                                   capture_output=True, text=True).stdout.split()
        names = [n for n in undefined if n != "U"]
        if names:
            raise ToolError("undefined label: " + ", ".join(names))
        dump = subprocess.run([objdump, "-d", "-M", "no-aliases,numeric", o_path],
                              capture_output=True, text=True).stdout
    finally:
        shutil.rmtree(tmp, ignore_errors=True)

    insns = []
    for line in dump.splitlines():
        parts = line.split("\t")
        if len(parts) < 3 or not parts[0].strip().endswith(":"):
            continue
        try:
            addr = int(parts[0].strip()[:-1], 16)
            word = int(parts[1].strip(), 16)
        except ValueError:
            continue
        size = 4 if len(parts[1].strip()) == 8 else 2
        text = " ".join(p.strip() for p in parts[2:])
        insns.append((addr, size, word, text))
    if not insns:
        raise ToolError("the program has no instructions")
    return insns


def fix_line_numbers(text):
    # The assembler sees three lines of setup before the program.
    def shift(m):
        return "  line %d:" % max(1, int(m.group(1)) - 3)
    return re.sub(r"line (\d+):", shift, text).rstrip()


def to_words(insns):
    image = bytearray()
    notes = {}
    for addr, size, word, text in insns:
        if addr != len(image):
            image += bytes(addr - len(image))
        image += word.to_bytes(size, "little")
        notes.setdefault(addr // 4, []).append(text)
    while len(image) % 4:
        image += b"\x00"
    words = list(struct.unpack("<%dI" % (len(image) // 4), bytes(image)))
    return words, notes


def real_sources(word):
    """Which of the rs1 and rs2 fields are operands of this instruction."""
    op = word & 0x7F
    if op in (0x37, 0x17, 0x6F):
        return False, False
    if op in (0x63, 0x23, 0x33):
        return True, True
    if op in (0x67, 0x03, 0x13):
        return True, False
    return False, False


def hazards(insns):
    """The BIO decodes x16 to x31 from the rs1 and rs2 bit fields of every
    32 bit instruction, immediates included. Report the ones that bite."""
    notes = []
    for addr, size, word, text in insns:
        where = "0x%03X  %s" % (addr, text)
        if size != 4:
            continue
        rs1, rs2 = (word >> 15) & 31, (word >> 20) & 31
        real1, real2 = real_sources(word)
        if not real1 and rs1 == 20:
            notes.append(("warn", where, "bits 19:15 read as x20, the core waits a quantum here"))
        if not real1 and 16 <= rs1 <= 19:
            notes.append(("warn", where, "bits 19:15 read as x%d, a word is taken from FIFO %d"
                          % (rs1, rs1 - 16)))
        if not real1 and rs1 == 30:
            notes.append(("warn", where, "bits 19:15 read as x30, the core waits for an event"))
        if not real2 and rs2 == 20:
            notes.append(("warn", where, "bits 24:20 read as x20, the core waits a quantum here"))
        if (real1 and rs1 == 20) or (real2 and rs2 == 20):
            notes.append(("warn", where, "x20 used as a source waits a quantum on every cycle "
                          "it is decoded. Write to x20 instead"))
    return notes


def report(insns, source, words):
    problems = 0
    for kind, where, text in hazards(insns):
        print("WARNING %s\n        %s" % (where, text))
        problems += 1
    for text in abi_warnings(source):
        print("WARNING " + text)
        problems += 1
    if any(size == 2 for _, size, _, _ in insns):
        print("NOTE    compressed instructions are not hazard checked")
    if len(words) > IMEM_WORDS:
        raise ToolError("program is %d words, a core holds %d" % (len(words), IMEM_WORDS))
    return problems


def safe_name(path, given):
    name = given or os.path.splitext(os.path.basename(path))[0]
    name = re.sub(r"\W", "_", name)
    if not name or name[0].isdigit():
        name = "bio_" + name
    return name


def listing(words, notes):
    rows = []
    for i, w in enumerate(words):
        rows.append((w, "%03X: %s" % (4 * i, "; ".join(notes.get(i, [])))))
    return rows


def write_header(path, name, words, notes, source_file):
    guard = "BIO_" + name.upper() + "_H"
    lines = ["/*",
             " * %s.h: BIO program, made by biotool from %s" % (name, source_file),
             " *",
             " * Load with bio_load_code_words(core, %s_program, %s_WORDS)." % (name, name.upper()),
             " */",
             "",
             "#ifndef " + guard,
             "#define " + guard,
             "",
             "#include <stdint.h>",
             "",
             "#define %s_WORDS %du" % (name.upper(), len(words)),
             "",
             "static const uint32_t %s_program[] = {" % name]
    for w, text in listing(words, notes):
        lines.append("    0x%08X,  /* %s */" % (w, text))
    lines += ["};", "", "#endif", ""]
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines))


def write_python(path, name, words, notes, source_file):
    lines = ["# %s.py: BIO program, made by biotool from %s" % (name, source_file),
             "#",
             "# import baobio, %s" % name,
             "# core = baobio.Core(0, %s.PROGRAM)" % name,
             "",
             "import array",
             "",
             "PROGRAM = array.array(\"I\", ["]
    for w, text in listing(words, notes):
        lines.append("    0x%08X,  # %s" % (w, text))
    lines += ["])", ""]
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines))


def load_program(args):
    with open(args.program) as f:
        source = f.read()
    sdk = find_sdk(args.sdk)
    insns = assemble(source, args.compress, sdk)
    words, notes = to_words(insns)
    problems = report(insns, source, words)
    return source, insns, words, notes, problems, sdk


def cmd_build(args):
    source, insns, words, notes, problems, _ = load_program(args)
    name = safe_name(args.program, args.name)
    out = args.out or os.path.dirname(os.path.abspath(args.program))
    os.makedirs(out, exist_ok=True)
    source_file = os.path.basename(args.program)
    h_path = os.path.join(out, name + ".h")
    py_path = os.path.join(out, name + ".py")
    write_header(h_path, name, words, notes, source_file)
    write_python(py_path, name, words, notes, source_file)
    print("%d words, %d warnings" % (len(words), problems))
    print("wrote " + h_path)
    print("wrote " + py_path)
    return 0


def cmd_check(args):
    _, insns, words, notes, problems, _ = load_program(args)
    for w, text in listing(words, notes):
        print("  0x%08X  %s" % (w, text))
    print("%d words, %d warnings" % (len(words), problems))
    return 1 if problems else 0


def parse_pins(text):
    mask = 0
    names = []
    if not text:
        return mask, names
    for item in text.split(","):
        item = item.strip().upper()
        m = re.fullmatch(r"P([BC])(\d+)", item)
        if m:
            number = int(m.group(2)) + (16 if m.group(1) == "C" else 0)
        elif item.isdigit():
            number = int(item)
        else:
            raise ToolError("pin %s is not PB0 to PB15, PC0 to PC15 or a BIO pin number" % item)
        if number > 31 or (m and int(m.group(2)) > 15):
            raise ToolError("pin %s is out of range" % item)
        mask |= 1 << number
        names.append(number)
    return mask, names


def pin_name(number):
    return "P%s%d" % ("B" if number < 16 else "C", number % 16)


def parse_push(text):
    if not text:
        return 0, []
    try:
        fifo, values = text.split("=", 1)
        words = [int(v, 0) & 0xFFFFFFFF for v in values.split(",") if v.strip()]
        fifo = int(fifo)
    except ValueError:
        raise ToolError("push is written FIFO=VALUE,VALUE, for example 0=10,20,30")
    if not 0 <= fifo <= 3 or len(words) > 64:
        raise ToolError("push takes FIFO 0 to 3 and at most 64 words")
    return fifo, words


def divider_for(args):
    if args.divider is not None:
        if not 0 <= args.divider <= 65535:
            raise ToolError("divider is 0 to 65535")
        return args.divider
    if not args.frequency:
        return 0
    if args.frequency >= FCLK_HZ:
        return 0
    div = max(1, min(65535, round(FCLK_HZ / args.frequency)))
    return div


def cmd_sim(args):
    _, insns, words, notes, problems, sdk = load_program(args)
    if not sdk:
        raise ToolError("sim needs the Dabao SDK. Pass --sdk or set DABAO_SDK")
    here = os.path.dirname(os.path.abspath(__file__))
    runner = os.path.join(here, "biotool_runner.elf")
    if not os.path.isfile(runner):
        runner = os.path.join(sdk, "build", "biotool_runner.elf")
    if not os.path.isfile(runner):
        raise ToolError("biotool_runner.elf not found beside biotool.py")
    # baoemu sits beside the SDK, or inside it
    for place in (os.path.dirname(sdk), sdk):
        sys.path.insert(0, os.path.join(place, "baoemu", "python"))
    try:
        from baoemu import Bao
    except (ImportError, OSError) as e:
        raise ToolError("baoemu did not load: %s" % e)

    pin_mask, pin_list = parse_pins(args.pins)
    push_fifo, push_words = parse_push(args.push)
    read_mask = 0
    for item in (args.read or "").split(","):
        if item.strip():
            read_mask |= 1 << int(item)
    div = divider_for(args)
    quantum_hz = FCLK_HZ / div if div else FCLK_HZ

    chip = Bao()
    edges = {n: [] for n in pin_list}
    level = {n: None for n in pin_list}

    def on_gpio(port, out, oe):
        if port not in (1, 2):
            return
        base = 0 if port == 1 else 16
        now = chip.cycles
        for n in pin_list:
            if not base <= n < base + 16:
                continue
            bit = n - base
            value = (out >> bit) & 1 if (oe >> bit) & 1 else None
            if value != level[n]:
                level[n] = value
                edges[n].append((now, value))

    chip.on_gpio(on_gpio)
    chip.set_uart_instant(True)
    chip.load(runner)
    chip.run_ms(5)
    job = chip.symbol("biotool_job")
    if not job:
        raise ToolError("biotool_runner.elf has no biotool_job")
    head = struct.pack("<9I", 0, args.core, len(words), div, 0, pin_mask,
                       read_mask, push_fifo, len(push_words))
    push_area = struct.pack("<64I", *(push_words + [0] * (64 - len(push_words))))
    program = struct.pack("<%dI" % len(words), *words)
    chip.write(job, head + push_area + program)
    chip.write(job, struct.pack("<I", 1))
    start = chip.cycles
    chip.run_ms(args.ms + 2)
    console = chip.console(2)

    print("core %d, %d words, quantum %s, ran %g ms"
          % (args.core, len(words), hz_text(quantum_hz), args.ms))
    if "ERR" in console or "START" not in console:
        print("runner said: " + console.strip().replace("\r\n", " | "))
        return 1
    for n in pin_list:
        print("  %-5s %s" % (pin_name(n), describe_pin(edges[n], start)))
    got = {}
    for m in re.finditer(r"F(\d) ([0-9a-f]{8})", console):
        got.setdefault(int(m.group(1)), []).append(int(m.group(2), 16))
    for fifo in sorted(got):
        shown = ", ".join("0x%X" % v for v in got[fifo][:32])
        more = "" if len(got[fifo]) <= 32 else " and %d more" % (len(got[fifo]) - 32)
        print("  FIFO %d gave %d words: %s%s" % (fifo, len(got[fifo]), shown, more))
    for fifo in range(4):
        if (read_mask >> fifo) & 1 and fifo not in got:
            print("  FIFO %d gave nothing" % fifo)
    trap = re.search(r"TRAP ([0-9a-f]+)", console)
    if trap:
        print("  core trapped at 0x%03X" % int(trap.group(1), 16))
    else:
        dbg = chip.peek32(0x50124090 + 4 * args.core)
        print("  core running, pc 0x%03X" % (dbg & 0xFFF))
    return 0


def hz_text(hz):
    if hz >= 1e6:
        return "%.6g MHz" % (hz / 1e6)
    if hz >= 1e3:
        return "%.6g kHz" % (hz / 1e3)
    return "%.6g Hz" % hz


def describe_pin(changes, start):
    driven = [(c, v) for c, v in changes if v is not None]
    if not driven:
        return "never driven"
    if len(driven) < 4:
        steps = ", ".join("%s at %.3f us" % ("high" if v else "low", (c - start) / ACLK_HZ * 1e6)
                          for c, v in driven)
        return "%d changes: %s" % (len(driven), steps)
    rises = [c for c, v in driven if v == 1]
    periods = [b - a for a, b in zip(rises, rises[1:])][2:]
    highs = []
    for (c0, v0), (c1, _) in zip(driven, driven[1:]):
        if v0 == 1:
            highs.append(c1 - c0)
    highs = highs[2:]
    if not periods or not highs:
        return "%d changes" % len(driven)
    period = statistics.median(periods)
    steady = "steady" if max(periods) == min(periods) else \
        "period %g to %g us" % (min(periods) / ACLK_HZ * 1e6, max(periods) / ACLK_HZ * 1e6)
    duty = 100.0 * statistics.median(highs) / period
    return "%s, %.1f%% high, %d edges, %s" % (hz_text(ACLK_HZ / period), duty, len(driven), steady)


def cmd_regs(args):
    print("BIO register names (cores have x1 to x15 as plain registers)")
    for name, num, text in BIO_REGS:
        print("  %-9s x%-3d %s" % (name, num, text))
    return 0


def main():
    top = argparse.ArgumentParser(description="Build, check and simulate BIO programs")
    sub = top.add_subparsers(dest="cmd")

    def common(p):
        p.add_argument("program")
        p.add_argument("--compress", action="store_true",
                       help="allow 16 bit instructions (not hazard checked)")
        p.add_argument("--sdk", help="Dabao SDK folder")

    p = sub.add_parser("build", help="write NAME.h and NAME.py")
    common(p)
    p.add_argument("--name")
    p.add_argument("--out")
    p.set_defaults(fn=cmd_build)

    p = sub.add_parser("check", help="list the program and its warnings")
    common(p)
    p.set_defaults(fn=cmd_check)

    p = sub.add_parser("sim", help="run the program in baoemu")
    common(p)
    p.add_argument("--core", type=int, default=0, choices=range(4))
    p.add_argument("--frequency", type=float, help="quantum rate in Hz")
    p.add_argument("--divider", type=int, help="quantum divider, 0 to 65535")
    p.add_argument("--pins", help="pins to hand to the BIO and watch, for example PB2,PC0")
    p.add_argument("--push", help="words to feed a FIFO, for example 0=10,20,30")
    p.add_argument("--read", help="FIFOs to read from the host side, for example 1")
    p.add_argument("--ms", type=float, default=2.0, help="how long to run")
    p.set_defaults(fn=cmd_sim)

    p = sub.add_parser("regs", help="list the BIO register names")
    p.set_defaults(fn=cmd_regs)

    args = top.parse_args()
    if not args.cmd:
        print(__doc__)
        return 2
    try:
        return args.fn(args)
    except ToolError as e:
        print("biotool: %s" % e)
        return 1
    except FileNotFoundError as e:
        print("biotool: %s not found" % e.filename)
        return 1


if __name__ == "__main__":
    sys.exit(main())
