#!/usr/bin/env python3
#
# fuzz_core.py: random core functions run in the emulator and checked against Python
#
# Copyright (c) 2026 Armstrong Subero
# SPDX-License-Identifier: Apache-2.0
#
# Usage: python tests/fuzz_core.py SDK_FOLDER [count] [seed]

import ast
import os
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SDK = os.path.abspath(sys.argv[1])
COUNT = int(sys.argv[2]) if len(sys.argv) > 2 else 200
SEED = int(sys.argv[3]) if len(sys.argv) > 3 else 1

sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(SDK, "..", "baoemu", "python"))
sys.path.insert(0, os.environ.get("BAOEMU_PY",
                                  os.path.join(SDK, "baoemu", "python")))

import bioc

from baoemu import Bao

WORD = 0xFFFFFFFF
SETS = 6
LOCALS = 6
NUMBERS = (0, 1, 2, 3, 7, 15, 16, 17, 18, 19, 20, 21, 30, 31, 32, 48, 255,
           256, 1024, 0x7FF, 0x800, 0xFFF, 0x1000, 0x10000, 0x14000,
           0x80000, 0xFFFFF, 0x100000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE,
           0xFFFFFFFF)


class U:
    """A 32 bit number without a sign, as a core holds it."""

    __slots__ = ("v",)

    def __init__(self, v):
        self.v = int(v) & WORD

    def __index__(self):
        return self.v

    def __bool__(self):
        return self.v != 0

    def __hash__(self):
        return self.v


def num(x):
    return x.v if isinstance(x, U) else int(x) & WORD


def op(name, fn):
    setattr(U, "__%s__" % name, lambda a, b: U(fn(a.v, num(b))))
    setattr(U, "__r%s__" % name, lambda a, b: U(fn(num(b), a.v)))


for name, fn in (("add", lambda a, b: a + b), ("sub", lambda a, b: a - b),
                 ("mul", lambda a, b: a * b),
                 ("floordiv", lambda a, b: a // b),
                 ("mod", lambda a, b: a % b), ("and", lambda a, b: a & b),
                 ("or", lambda a, b: a | b), ("xor", lambda a, b: a ^ b),
                 ("lshift", lambda a, b: a << b),
                 ("rshift", lambda a, b: a >> b)):
    op(name, fn)

for name, fn in (("lt", lambda a, b: a < b), ("le", lambda a, b: a <= b),
                 ("gt", lambda a, b: a > b), ("ge", lambda a, b: a >= b),
                 ("eq", lambda a, b: a == b), ("ne", lambda a, b: a != b)):
    setattr(U, "__%s__" % name,
            lambda a, b, fn=fn: U(fn(a.v, num(b))))

U.__rmul__ = lambda a, b: b * a.v if isinstance(b, list) \
    else U(num(b) * a.v)
U.__neg__ = lambda a: U(-a.v)
U.__invert__ = lambda a: U(~a.v)


class Wrap(ast.NodeTransformer):
    """Every number and every not becomes a U."""

    def visit_Constant(self, node):
        if isinstance(node.value, (int, bool)):
            return ast.Call(ast.Name("U", ast.Load()), [node], [])

        return node

    def visit_UnaryOp(self, node):
        self.generic_visit(node)

        if isinstance(node.op, ast.Not):
            return ast.Call(ast.Name("U", ast.Load()), [node], [])

        return node


class Done(Exception):
    pass


def reference(source, args):
    tree = ast.parse(source)
    tree.body = [n for n in tree.body
                 if isinstance(n, (ast.FunctionDef, ast.Assign))]
    tree = Wrap().visit(tree)
    ast.fix_missing_locations(tree)
    feed = [U(a) for a in args]
    out = []

    def get():
        if not feed:
            raise Done()

        return feed.pop(0)

    space = {"U": U, "get": get, "put": lambda v: out.append(num(v)),
             "range": lambda *a: (U(i) for i in range(*[num(x) for x in a]))}

    exec(compile(tree, "case", "exec"), space)

    try:
        space["fuzz"]()
    except Done:
        pass

    return out


class Maker:
    def __init__(self, rng):
        self.r = rng
        self.loop = 0
        self.box = False
        self.names = ["v%d" % i for i in range(LOCALS)]

    def number(self):
        pick = self.r.random()

        if pick < 0.6:
            return self.r.choice(NUMBERS)

        if pick < 0.8:
            return self.r.randrange(0, 64)

        return self.r.getrandbits(32)

    def leaf(self, scope):
        if self.r.random() < 0.55:
            return self.r.choice(scope)

        value = self.number()

        return hex(value) if value > 255 else str(value)

    def expr(self, scope, depth=0):
        r = self.r

        if depth > 3 or r.random() < 0.25:
            return self.leaf(scope)

        a = self.expr(scope, depth + 1)
        b = self.expr(scope, depth + 1)
        kind = r.randrange(13)

        if kind < 4:
            return "(%s %s %s)" % (a, r.choice("+-*&|^"), b)

        if kind == 4:
            return "(%s %s (%s | 1))" % (a, r.choice(("//", "%")), b)

        if kind == 5:
            return "(%s %s (%s & 31))" % (a, r.choice(("<<", ">>")), b)

        if kind == 6:
            return "(%s %s %s)" % (a, r.choice(("<<", ">>")),
                                   r.choice((1, 7, 15, 16, 17, 18, 19, 20,
                                             23, 30, 31)))

        if kind == 7:
            return "(%s%s)" % (r.choice(("-", "~", "not ")), a)

        if kind == 8:
            return "(%s %s %s)" % (a, r.choice(("==", "!=", "<", "<=", ">",
                                                 ">=")), b)

        if kind == 9:
            return "(%s %s %s)" % (a, r.choice(("and", "or")), b)

        if kind == 10:
            return "(%s if %s else %s)" % (a, self.expr(scope, depth + 1), b)

        if kind == 11:
            if self.box and scope is not self.names_in_mix \
                    and r.random() < 0.5:
                return "box[%s %% 5]" % a

            return "TABLE[%s & 7]" % a

        if scope is not self.names_in_mix:
            return "mix(%s, %s)" % (a, b)

        return "(%s < %s < %s)" % (a, b, self.leaf(scope))

    names_in_mix = ["x", "y"]

    def block(self, scope, depth, pad):
        r = self.r
        out = []

        for _ in range(r.randrange(1, 4)):
            kind = r.randrange(10) if depth < 2 else r.randrange(5)
            target = r.choice(self.names)

            if kind < 3 and r.random() < 0.2:
                out.append("%sbox[%s %% 5] = %s" % (pad, self.expr(scope, 2),
                                                    self.expr(scope)))
            elif kind < 3:
                out.append("%s%s = %s" % (pad, target, self.expr(scope)))
            elif kind < 5:
                out.append("%s%s %s= %s" % (pad, target, r.choice("+-*&|^"),
                                            self.expr(scope)))
            elif kind < 7:
                out.append("%sif %s:" % (pad, self.expr(scope)))
                out += self.block(scope, depth + 1, pad + "    ")

                if r.random() < 0.4:
                    out.append("%selif %s:" % (pad, self.expr(scope)))
                    out += self.block(scope, depth + 1, pad + "    ")

                if r.random() < 0.5:
                    out.append("%selse:" % pad)
                    out += self.block(scope, depth + 1, pad + "    ")
            elif kind < 9:
                self.loop += 1
                i = "i%d" % self.loop
                pick = r.randrange(3)

                if pick == 0:
                    head = "range(%d)" % r.randrange(0, 6)
                elif pick == 1:
                    head = "range(%d, %d, %d)" % (r.randrange(0, 20),
                                                  r.randrange(0, 40),
                                                  r.randrange(1, 9))
                else:
                    head = "range(%s & 7)" % self.expr(scope, 2)

                out.append("%sfor %s in %s:" % (pad, i, head))
                out += self.block(scope + [i], depth + 1, pad + "    ")

                if r.random() < 0.3:
                    out.append("%s    if %s:" % (pad, self.expr(scope + [i])))
                    out.append("%s        %s" % (pad, r.choice(("break",
                                                               "continue"))))
            else:
                self.loop += 1
                n = "n%d" % self.loop
                out.append("%s%s = %s & 7" % (pad, n, self.expr(scope, 2)))
                out.append("%swhile %s:" % (pad, n))
                out.append("%s    %s -= 1" % (pad, n))
                out += self.block(scope, depth + 1, pad + "    ")

                if r.random() < 0.3:
                    out.append("%s    if %s:" % (pad, self.expr(scope)))
                    out.append("%s        %s" % (pad, r.choice(("break",
                                                               "continue"))))

        return out

    def source(self):
        r = self.r
        table = ", ".join(hex(self.number()) for _ in range(8))
        scope = ["a", "b", "c"] + self.names
        out = ["import biorun", "",
               "TABLE = (%s)" % table, "", "",
               "def mix(x, y):",
               "    return %s" % self.expr(self.names_in_mix, 1), "", "",
               "def fuzz():",
               "    while True:",
               "        a = get()", "        b = get()", "        c = get()"]

        for name in self.names:
            out.append("        %s = %s" % (name, self.expr(["a", "b", "c"],
                                                           2)))

        out.append("        box = [%s] * 5" % self.expr(["a", "b", "c"], 2))
        self.box = True
        out += self.block(scope, 0, "        ")
        out += ["        put(%s)" % name for name in self.names]
        out.append("        put(box[0] ^ box[1] ^ box[2] ^ box[3] ^ box[4])")
        out += ["", "", "biorun.run(fuzz, 0)", ""]

        return "\n".join(out)


def runner_elf():
    elf = os.path.join(SDK, "build", "bioc_runner.elf")

    if os.path.exists(elf):
        return elf

    target = os.path.join(SDK, "examples", "bioc_runner")

    shutil.rmtree(target, ignore_errors=True)
    shutil.copytree(os.path.join(HERE, "runner"), target)

    if os.name == "nt":
        command = ["cmd", "/c", "bao_flash.bat", "build", "bioc_runner"]
    else:
        command = ["bash", "bao_flash.sh", "build", "bioc_runner"]

    done = subprocess.run(command, cwd=SDK, capture_output=True, text=True)

    if "BUILD SUCCESS" not in done.stdout:
        sys.exit(done.stdout[-2000:] + done.stderr[-2000:])

    return elf


def on_core(elf, words, args, want):
    chip = Bao()
    chip.set_uart_instant(True)
    chip.load(elf)
    chip.run_ms(5)

    job = chip.symbol("biotool_job")
    head = struct.pack("<9I", 0, 0, len(words), 0, 0, 0, 1 << 2, 0,
                       len(args))
    push = struct.pack("<64I", *(list(args) + [0] * (64 - len(args))))

    chip.write(job, head + push + struct.pack("<%dI" % len(words), *words))
    chip.write(job, struct.pack("<I", 1))

    got = []

    for _ in range(40):
        chip.run_ms(5)
        got = [int(m, 16) for m in re.findall(r"F2 ([0-9a-f]{8})",
                                              chip.console(2))]

        if len(got) >= want:
            break

    return got


def main():
    elf = runner_elf()
    rng = random.Random(SEED)
    folder = tempfile.mkdtemp(prefix="bioc_fuzz_")
    path = os.path.join(folder, "code.py")
    good = bad = big = named = rewritten = 0

    for case in range(COUNT):
        source = Maker(rng).source()
        args = [rng.choice(NUMBERS) if rng.random() < 0.5
                else rng.getrandbits(32) for _ in range(3 * SETS)]

        with open(path, "w") as f:
            f.write(source)

        try:
            job = bioc.py_job(bioc.PyProgram(path), "fuzz", 0, "s")
        except bioc.BuildError as e:
            if "the core has room" in str(e):
                big += 1
                continue

            if "must not name an address" in str(e):
                named += 1
                continue

            print("case %d: bioc refused it: %s" % (case, e))
            bad += 1
            shutil.copy(path, os.path.join(folder, "bad_%d.py" % case))
            continue

        want = reference(source, args)
        got = on_core(elf, job[2], args, len(want))
        rewritten += len(job[4])

        if got == want:
            good += 1
        else:
            bad += 1
            keep = os.path.join(folder, "bad_%d.py" % case)
            shutil.copy(path, keep)
            print("case %d differs, kept as %s" % (case, keep))
            print("  args  %s" % " ".join("%X" % a for a in args))
            print("  want  %s" % " ".join("%X" % v for v in want))
            print("  core  %s" % " ".join("%X" % v for v in got))

        if (case + 1) % 50 == 0:
            print("%d cases: %d the same, %d differ, %d too big"
                  % (case + 1, good, bad, big))
            sys.stdout.flush()

    print("fuzz: %d of %d the same, %d too big for a core, %d refused for "
          "a number in the boot chain or key region, %d instructions "
          "rewritten, seed %d" % (good, good + bad, big, named, rewritten,
                                  SEED))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
