"""
fuzz_stack.py: random stack runaways and random normal programs on baoemu

Copyright (c) 2026 Armstrong Subero
SPDX-License-Identifier: Apache-2.0

Usage:
  python3 third_party/freertos/tests/fuzz_stack.py [--runs N] [--seed N]

The programs are for baoemu only. Never flash one.
"""

import os
import random
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SDK = os.environ.get("DABAO_SDK") or os.path.abspath(os.path.join(HERE, "..", "..", ".."))
# baoemu sits beside the SDK, or inside it
for place in (os.path.dirname(SDK), SDK):
    sys.path.insert(0, os.path.join(place, "baoemu", "python"))
if "BAOEMU_PY" in os.environ:
    sys.path.insert(0, os.environ["BAOEMU_PY"])

M32 = 0xFFFFFFFF
RTOS_CONTEXTS = ["task", "first", "critical", "suspended", "soft_timer", "isr", "tick_hook",
                 "idle_hook", "before_scheduler", "busy"]
BARE_CONTEXTS = ["bare_main", "bare_masked", "bare_isr", "bare_busy"]

HEAD = """
#include "bao.h"
#include "hardware/irq.h"
#include "hardware/regs/timer.h"
#pragma GCC diagnostic ignored "-Winfinite-recursion"

static void timer0_start(uint32_t hz, irq_handler_t fn)
{
    TIMER0_EN = 0;
    TIMER0_EV_ENABLE = 0;
    TIMER0_EV_PENDING = 1;
    TIMER0_LOAD = (ACLK_HZ / hz) - 1UL;
    TIMER0_RELOAD = (ACLK_HZ / hz) - 1UL;
    irq_set_handler(IRQ_TIMER0, fn);
    TIMER0_EV_ENABLE = 1;
    irq_enable(IRQ_TIMER0);
    TIMER0_EN = 1;
}

static volatile uint32_t beats;
static void on_beat(uint32_t p) { (void)p; beats++; }
"""

RTOS_HEAD = """
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "timers.h"
"""


def runaway_functions(rng):
    """One to three functions that call each other without end."""
    count = rng.randint(1, 3)
    text = "".join("static uint32_t f%d(uint32_t n);\n" % i for i in range(count))
    for i in range(count):
        words = int(2 ** rng.uniform(0, 14))
        lines = ["static uint32_t __attribute__((noinline)) f%d(uint32_t n)" % i, "{",
                 "    volatile uint32_t pad[%d];" % words]
        for _ in range(rng.randint(1, 4)):
            lines.append("    pad[%d] = n ^ 0x%XU;" % (rng.randrange(words), rng.getrandbits(32)))
        if rng.random() < 0.3:
            lines.append("    n += pad[%d];" % rng.randrange(words))
        if rng.random() < 0.2:
            lines.append("    ((volatile uint8_t*)pad)[%d] = (uint8_t)n;" % rng.randrange(words * 4))
        lines.append("    return f%d(n + 1) + pad[%d];" % ((i + 1) % count, rng.randrange(words)))
        lines.append("}")
        text += "\n".join(lines) + "\n"
    return text


def runaway_program(rng, context):
    hz = rng.choice([500, 2000, 20000])
    body = runaway_functions(rng)
    if context.startswith("bare"):
        text = HEAD + body
        text += "static void on_runaway(uint32_t p) { f0(p); }\n"
        text += "int main(void)\n{\n    bao_init();\n    mini_printf(\"go\\r\\n\");\n"
        if context == "bare_isr":
            text += "    irq_init();\n    timer0_start(%d, on_runaway);\n    for (;;) { }\n" % hz
        elif context == "bare_busy":
            text += "    irq_init();\n    timer0_start(%d, on_beat);\n    f0(1);\n" % hz
        elif context == "bare_masked":
            text += "    __asm__ volatile (\"csrci mstatus, 8\");\n    f0(1);\n"
        else:
            text += "    f0(1);\n"
        return text + "    for (;;) { }\n}\n"

    wait = rng.randint(1, 6)
    stack = rng.choice([256, 384, 512, 1024, 3000])
    text = HEAD + RTOS_HEAD + body
    text += "static volatile int armed;\n"
    text += "static void on_runaway(uint32_t p) { f0(p); }\n"
    text += "static void on_soft_timer(TimerHandle_t t) { (void)t; f0(1); }\n"
    text += "void vApplicationTickHook(void) { %s }\n" % (
        "if (armed && xTaskGetTickCountFromISR() > %d) f0(1);" % wait if context == "tick_hook" else "")
    text += "void vApplicationIdleHook(void) { %s }\n" % (
        "if (armed) f0(1);" if context == "idle_hook" else "")
    text += "void vApplicationMallocFailedHook(void) { }\n"
    text += "static QueueHandle_t q;\n"
    text += ("static void talker(void* a) { uint32_t v = 0; (void)a; for (;;) { xQueueSend(q, &v, 1); v++; "
             "if ((v & 15) == 0) vTaskDelay(1); } }\n")
    text += "static void hearer(void* a) { uint32_t v; (void)a; for (;;) xQueueReceive(q, &v, portMAX_DELAY); }\n"
    text += "static void greedy(void* a)\n{\n    (void)a;\n"
    if context == "critical":
        text += "    vTaskDelay(%d);\n    taskENTER_CRITICAL();\n    f0(1);\n" % wait
    elif context == "suspended":
        text += "    vTaskDelay(%d);\n    vTaskSuspendAll();\n    f0(1);\n" % wait
    elif context == "first":
        text += "    f0(1);\n"
    elif context == "isr":
        text += "    vTaskDelay(%d);\n    timer0_start(%d, on_runaway);\n    for (;;) vTaskDelay(1);\n" % (wait, hz)
    elif context == "busy":
        text += "    timer0_start(%d, on_beat);\n    vTaskDelay(%d);\n    f0(1);\n" % (hz, wait)
    elif context in ("tick_hook", "idle_hook"):
        text += "    armed = 1;\n    for (;;) vTaskDelay(100);\n"
    elif context == "soft_timer":
        text += ("    xTimerStart(xTimerCreate(\"t\", %d, pdFALSE, 0, on_soft_timer), 1);\n"
                 "    for (;;) vTaskDelay(100);\n" % wait)
    else:
        text += "    vTaskDelay(%d);\n    f0(1);\n" % wait
    text += "    for (;;) { }\n}\n"
    text += "int main(void)\n{\n    bao_init();\n    mini_printf(\"go\\r\\n\");\n"
    if context == "before_scheduler":
        text += "    f0(1);\n"
    text += "    q = xQueueCreate(8, 4);\n"
    if context != "idle_hook" and context != "first":
        text += "    xTaskCreate(talker, \"talker\", 256, 0, 1, 0);\n    xTaskCreate(hearer, \"hearer\", 256, 0, %d, 0);\n" % rng.randint(1, 2)
    text += "    xTaskCreate(greedy, \"greedy\", %d, 0, %d, 0);\n" % (stack, rng.randint(1, 5))
    return text + "    vTaskStartScheduler();\n    for (;;) { }\n}\n"


def normal_program(rng):
    """Tasks that each work out a number. Returns the program and the line it must print."""
    tasks = rng.randint(2, 6)
    text = HEAD + RTOS_HEAD
    text += "void vApplicationTickHook(void) { }\nvoid vApplicationIdleHook(void) { }\nvoid vApplicationMallocFailedHook(void) { }\n"
    text += "static volatile uint32_t total[%d];\nstatic SemaphoreHandle_t lock, done;\nstatic QueueHandle_t q;\nstatic uint32_t shared;\n" % tasks
    text += ("static uint32_t __attribute__((noinline)) deep(uint32_t n, uint32_t v)\n{\n    volatile uint32_t pad[4];\n"
             "    pad[n & 3] = v * 2654435761U + n;\n    if (n == 0) return pad[0];\n"
             "    return deep(n - 1, pad[n & 3]) ^ pad[n & 3];\n}\n")

    def deep(n, v):
        p = (v * 2654435761 + n) & M32
        return p if n == 0 else deep(n - 1, p) ^ p

    want, shared = [], 0
    for t in range(tasks):
        value = seed = rng.getrandbits(32)
        text += "static void w%d(void* a)\n{\n    uint32_t v = 0x%XU, r;\n    (void)a;\n" % (t, seed)
        rounds = rng.randint(3, 20)
        text += "    for (uint32_t i = 0; i < %d; i++) {\n" % rounds
        steps = []
        for _ in range(rng.randint(2, 6)):
            kind = rng.choice(["deep", "lock", "queue", "delay", "yield", "math", "critical"])
            k = rng.randint(1, 30)
            steps.append((kind, k))
            text += {
                "deep": "        v ^= deep(%d, v + i);\n" % k,
                "lock": "        xSemaphoreTake(lock, portMAX_DELAY); r = shared; %s shared = r + %d; xSemaphoreGive(lock);\n"
                        % ("vTaskDelay(1);" if k < 4 else "taskYIELD();", k),
                "queue": "        r = v; xQueueSend(q, &r, portMAX_DELAY); xQueueReceive(q, &r, portMAX_DELAY);\n",
                "delay": "        vTaskDelay(%d);\n" % (k % 4),
                "yield": "        taskYIELD();\n",
                "math": "        v = v * 1103515245U + 12345U + i; v ^= v >> %d;\n" % k,
                "critical": "        taskENTER_CRITICAL(); v += %dU; taskEXIT_CRITICAL();\n" % k,
            }[kind]
        for i in range(rounds):
            for kind, k in steps:
                if kind == "deep":
                    value ^= deep(k, (value + i) & M32)
                elif kind == "lock":
                    shared = (shared + k) & M32
                elif kind == "math":
                    value = (value * 1103515245 + 12345 + i) & M32
                    value ^= value >> k
                elif kind == "critical":
                    value = (value + k) & M32
        want.append(value)
        text += "    }\n    total[%d] = v;\n    xSemaphoreGive(done);\n    vTaskDelete(0);\n}\n" % t
    text += "static void judge(void* a)\n{\n    (void)a;\n"
    text += "    for (int i = 0; i < %d; i++) xSemaphoreTake(done, portMAX_DELAY);\n" % tasks
    text += "    mini_printf(\"SUM\");\n    for (int i = 0; i < %d; i++) mini_printf(\" %%08x\", total[i]);\n" % tasks
    text += "    mini_printf(\" %08x END\\r\\n\", shared);\n    for (;;) vTaskDelay(1000);\n}\n"
    text += "int main(void)\n{\n    bao_init();\n    lock = xSemaphoreCreateMutex();\n"
    text += "    done = xSemaphoreCreateCounting(8, 0);\n    q = xQueueCreate(%d, 4);\n" % rng.randint(tasks, 8)
    for t in range(tasks):
        text += "    xTaskCreate(w%d, \"w%d\", 512, 0, %d, 0);\n" % (t, t, rng.randint(1, 4))
    text += "    xTaskCreate(judge, \"judge\", 384, 0, 5, 0);\n"
    text += "    timer0_start(%d, on_beat);\n" % rng.choice([1000, 7000, 33000])
    text += "    vTaskStartScheduler();\n    for (;;) { }\n}\n"
    return text, "SUM " + " ".join("%08x" % v for v in want) + " %08x END" % shared


class Builder:
    """Lets bao_flash.sh build the SDK and the kernel once, then only compiles and links main."""

    def __init__(self, opt, rtos, tmp):
        self.opt = opt
        self.dir = os.path.join(tmp, ("rtos" if rtos else "bare") + opt)
        name = "zz_fuzz_base"
        example = os.path.join(SDK, "examples", name)
        shutil.rmtree(example, ignore_errors=True)
        os.makedirs(example)
        self.config = ""
        if rtos:
            open(os.path.join(example, "bao_rtos"), "w").close()
            self.config = ("#define configUSE_IDLE_HOOK 1\n#define configUSE_TICK_HOOK 1\n"
                           "#define configUSE_MALLOC_FAILED_HOOK 1\n")
            with open(os.path.join(example, "rtos_config.h"), "w") as f:
                f.write(self.config)
        hooks = "".join("void vApplication%sHook(void) { }\n" % h for h in ("Tick", "Idle", "MallocFailed"))
        with open(os.path.join(example, "main.c"), "w") as f:
            f.write("#include \"bao.h\"\n%sint main(void) { bao_init(); for (;;) { } }\n" % hooks)
        try:
            log = subprocess.run(["bash", "-x", os.path.join(SDK, "bao_flash.sh"), "build", name],
                                 env=dict(os.environ, BAO_OPT=opt), capture_output=True, text=True)
            if "BUILD SUCCESS" not in log.stdout:
                sys.exit("base build failed\n" + log.stdout[-2000:] + log.stderr[-2000:])
            lines = [l.lstrip("+ ") for l in log.stderr.splitlines()]
            self.cc = next(l for l in lines if " -o build/main.o " in l)
            self.link = next(l for l in lines if " -T bao1x.ld " in l)
            shutil.copytree(os.path.join(SDK, "build"), self.dir,
                            ignore=lambda d, n: [x for x in n if not x.endswith(".o")])
            shutil.copytree(example, os.path.join(self.dir, "inc"))
        finally:
            shutil.rmtree(example, ignore_errors=True)
            for ext in (".elf", ".bin", ".uf2"):
                path = os.path.join(SDK, "build", name + ext)
                if os.path.exists(path):
                    os.remove(path)
        self.cc = self.cc.replace("examples/" + name + "/main.c", os.path.join(self.dir, "main.c"))
        self.cc = self.cc.replace("-Iexamples/" + name, "-I" + os.path.join(self.dir, "inc"))
        self.cc = self.cc.replace(" -o build/", " -o %s/" % self.dir)
        self.link = self.link.replace("build/" + name + ".elf", self.dir + "/out.elf").replace(" build/", " %s/" % self.dir)

    def build(self, text):
        with open(os.path.join(self.dir, "main.c"), "w") as f:
            f.write(text)
        for command in (self.cc, self.link):
            done = subprocess.run(command, shell=True, cwd=SDK, capture_output=True, text=True)
            if done.returncode != 0:
                sys.exit("build failed\n" + done.stderr[-3000:] + "\n" + text)
        return os.path.join(self.dir, "out.elf")


def console(chip):
    out = chip.console()
    return out.decode("latin-1") if isinstance(out, bytes) else out


def run(elf, ms):
    from baoemu import Bao
    chip = Bao()
    chip.set_stop_on_exception(False)
    chip.load(elf)
    before = chip.read(0x603DA000, 0x2000)
    for _ in range(ms // 20):
        chip.run_ms(20)
        if chip.stop_reason == "guard" or " END" in console(chip):
            break
    out, reason, message = console(chip), chip.stop_reason, chip.stop_message
    touched = chip.read(0x603DA000, 0x2000) != before
    led = chip.pin("PB1") == 1
    chip.close()
    return out, reason, message, touched, led


def main():
    args = sys.argv[1:]
    runs = int(args[args.index("--runs") + 1]) if "--runs" in args else 200
    seed = int(args[args.index("--seed") + 1]) if "--seed" in args else random.randrange(1 << 30)
    rng = random.Random(seed)
    tmp = tempfile.mkdtemp(prefix="fuzz_stack_")
    failed, tally = 0, {}
    print("seed %d, %d programs" % (seed, runs), flush=True)
    try:
        builders = {(o, r): Builder(o, r, tmp) for o in ("-Og", "-Os", "-O2") for r in (True, False)}
        for i in range(runs):
            opt = rng.choice(["-Og", "-Os", "-O2"])
            if i % 2:
                context, (text, want) = "normal", normal_program(rng)
                out, reason, message, touched, led = run(builders[opt, True].build(text), 8000)
                good, how = want in out and reason != "guard" and not touched, "right checksum"
            else:
                context = (RTOS_CONTEXTS + BARE_CONTEXTS)[(i // 2) % 14]
                text = runaway_program(rng, context)
                out, reason, message, touched, led = run(builders[opt, not context.startswith("bare")].build(text), 60)
                good = "go" in out and reason != "guard" and not touched
                how = ("reported" if "STACK OVERFLOW" in out else "trap report" if "TRAP" in out else
                       "assert" if "ASSERT" in out else "halted with PB1 on" if led else "no report")
            if not good:
                failed += 1
                keep = os.path.join(SDK, "build", "fuzz_fail_%d.c" % i)
                shutil.copy(os.path.join(builders[opt, not context.startswith("bare")].dir, "main.c"), keep)
                print("FAIL %d %s %s: %s %s\n%s\nprogram kept in %s" % (i, context, opt, reason, message, out[-300:], keep), flush=True)
                how = "FAIL"
            tally.setdefault(context, {}).setdefault(how, 0)
            tally[context][how] += 1
            if (i + 1) % 100 == 0:
                print("%d done, %d failed" % (i + 1, failed), flush=True)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    for context in RTOS_CONTEXTS + BARE_CONTEXTS + ["normal"]:
        if context in tally:
            print("%-17s %s" % (context, ", ".join("%d %s" % (n, h) for h, n in sorted(tally[context].items()))))
    print("%d of %d passed" % (runs - failed, runs))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
