/*
 * classb.h
 * Rovari Class B safety library for the Baochip-1x
 * Armstrong Subero
 *
 * Self tests after IEC 60730 Annex H for CPU registers, program counter,
 * RAM, program memory, clock, stack and control flow.
 * Needs the MMU sandbox, a bao_mmu file beside main.c.
 *
 *   classb_startup();            once, before the main loop
 *   classb_run();                on each pass of the main loop
 *   void classb_fail_safe(code)  yours to write, must not return
 *
 * The clock test uses the RTC's RC oscillator, so its limits are wide.
 */

#ifndef CLASSB_H
#define CLASSB_H

#include <stdint.h>
#include "bao.h"
#include "hardware/rtc.h"
#include "hardware/wdt.h"

#define CLASSB_OK                   0x0000A5C3u
#define CLASSB_ERR_CPU              0x00000101u
#define CLASSB_ERR_PC               0x00000102u
#define CLASSB_ERR_RAM              0x00000103u
#define CLASSB_ERR_FLASH            0x00000104u
#define CLASSB_ERR_CLOCK            0x00000106u
#define CLASSB_ERR_STACK            0x0000010Bu
#define CLASSB_ERR_FLOW             0x0000010Eu
#define CLASSB_ERR_STATE            0x0000010Fu
#define CLASSB_PC_SIGNATURE         0x00007777u

/* Runtime RAM test block, in words. Interrupts are masked for one block. */
#ifndef CLASSB_RAM_BLOCK_WORDS
#define CLASSB_RAM_BLOCK_WORDS      64u
#endif

/* Program bytes folded into the CRC per classb_run() call */
#ifndef CLASSB_FLASH_CHUNK_BYTES
#define CLASSB_FLASH_CHUNK_BYTES    256u
#endif

/* Watchdog feed deadline. The chip resets at twice this. */
#ifndef CLASSB_WATCHDOG_MS
#define CLASSB_WATCHDOG_MS          250u
#endif

/* RTC divider: 23970 Hz / (2 * 1198) is 10 ticks a second */
#ifndef CLASSB_RTC_DIVIDER
#define CLASSB_RTC_DIVIDER          1197u
#endif
#define CLASSB_CLOCK_TICKS          10u

/*
 * Main clock milliseconds in CLASSB_CLOCK_TICKS RTC ticks.
 * 0 only records the value in classb_clock_last_ms.
 */
#ifndef CLASSB_CLOCK_EXPECTED_MS
#define CLASSB_CLOCK_EXPECTED_MS    1000u
#endif
#ifndef CLASSB_CLOCK_TOL_PCT
#define CLASSB_CLOCK_TOL_PCT        40u
#endif

#define CLASSB_STACK_CANARY_WORDS   4u

/* 1 builds in classb_inject for bench fault injection */
#ifndef CLASSB_FAULT_INJECTION
#define CLASSB_FAULT_INJECTION      0
#endif

#define CLASSB_INJECT_CPU       0x0001u
#define CLASSB_INJECT_PC        0x0002u
#define CLASSB_INJECT_RAM       0x0004u
#define CLASSB_INJECT_FLASH     0x0008u
#define CLASSB_INJECT_CLOCK     0x0010u
#define CLASSB_INJECT_STACK     0x0020u
#define CLASSB_INJECT_FLOW      0x0040u
#define CLASSB_INJECT_STATE     0x0100u

/* Safe state handler, written by the application. */
void classb_fail_safe(uint32_t code) __attribute__((noreturn));

uint32_t classb_cpu_test(void);
uint32_t classb_pc_test(void);
uint32_t classb_ram_block_test(uint32_t *start, uint32_t *end,
                               uint32_t *backup, uint32_t pattern);

/* Diagnostics */
volatile uint32_t classb_last_fault;
volatile uint32_t classb_flash_cycles;
volatile uint32_t classb_ram_cycles;
volatile uint32_t classb_clock_last_ms;
volatile uint32_t classb_image_crc;
#if CLASSB_FAULT_INJECTION
volatile uint32_t classb_inject;
#else
#define classb_inject 0u
#endif
uint32_t classb_cpu_saved_sp;

extern char _program_start[];
extern char _image_end[];
extern char _data_start[];
extern char _bss_end[];
extern char _main_stack_bottom[];
extern char _main_stack_top[];

#define CLASSB_IMAGE_SKIP   0x300u
#define CLASSB_BLOCK_BYTES  (CLASSB_RAM_BLOCK_WORDS * 4u)
#define CLASSB_CANARY       0xC1A5B5ACu

#define CLASSB_ID_CPU       0x0011u
#define CLASSB_ID_PC        0x0023u
#define CLASSB_ID_RAM       0x0045u
#define CLASSB_ID_FLASH     0x0089u
#define CLASSB_ID_STACK     0x0107u
#define CLASSB_ID_STATE     0x0209u
#define CLASSB_ID_CLOCK     0x0805u

#define CLASSB_ID_EVERY_RUN (CLASSB_ID_CPU + CLASSB_ID_PC + CLASSB_ID_RAM + \
                             CLASSB_ID_FLASH + CLASSB_ID_STACK + \
                             CLASSB_ID_STATE + CLASSB_ID_CLOCK)

/* CPU register test, x0 to x31, with interrupts masked */
__asm__(
"    .option push\n"
"    .option norelax\n"
"    .section .text.classb_cpu, \"ax\", @progbits\n"
".macro CLASSB_FILL pat\n"
"    li x1, \\pat\n"
"    mv x2, x1\n"
"    .irp r,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,"
"25,26,27,28,29,30,31\n"
"    li x\\r, \\pat\n"
"    .endr\n"
".endm\n"
".macro CLASSB_PAIR a, b\n"
"    bne x\\a, x\\b, classb_cpu_fail\n"
".endm\n"
".macro CLASSB_CHAIN pat\n"
"    CLASSB_PAIR 1, 2\n    CLASSB_PAIR 2, 3\n    CLASSB_PAIR 3, 4\n"
"    CLASSB_PAIR 4, 5\n    CLASSB_PAIR 5, 6\n    CLASSB_PAIR 6, 7\n"
"    CLASSB_PAIR 7, 8\n    CLASSB_PAIR 8, 9\n    CLASSB_PAIR 9, 10\n"
"    CLASSB_PAIR 10, 11\n  CLASSB_PAIR 11, 12\n  CLASSB_PAIR 12, 13\n"
"    CLASSB_PAIR 13, 14\n  CLASSB_PAIR 14, 15\n  CLASSB_PAIR 15, 16\n"
"    CLASSB_PAIR 16, 17\n  CLASSB_PAIR 17, 18\n  CLASSB_PAIR 18, 19\n"
"    CLASSB_PAIR 19, 20\n  CLASSB_PAIR 20, 21\n  CLASSB_PAIR 21, 22\n"
"    CLASSB_PAIR 22, 23\n  CLASSB_PAIR 23, 24\n  CLASSB_PAIR 24, 25\n"
"    CLASSB_PAIR 25, 26\n  CLASSB_PAIR 26, 27\n  CLASSB_PAIR 27, 28\n"
"    CLASSB_PAIR 28, 29\n  CLASSB_PAIR 29, 30\n  CLASSB_PAIR 30, 31\n"
"    li x3, \\pat\n"
"    bne x1, x3, classb_cpu_fail\n"
".endm\n"
"    .globl classb_cpu_test\n"
"    .type classb_cpu_test, @function\n"
"classb_cpu_test:\n"
"    addi sp, sp, -64\n"
"    sw ra, 0(sp)\n    sw gp, 4(sp)\n    sw tp, 8(sp)\n"
"    sw s0, 12(sp)\n   sw s1, 16(sp)\n   sw s2, 20(sp)\n"
"    sw s3, 24(sp)\n   sw s4, 28(sp)\n   sw s5, 32(sp)\n"
"    sw s6, 36(sp)\n   sw s7, 40(sp)\n   sw s8, 44(sp)\n"
"    sw s9, 48(sp)\n   sw s10, 52(sp)\n  sw s11, 56(sp)\n"
"    csrrci t0, " BAO_CSR_STATUS ", " BAO_STATUS_IE_IMM "\n"
"    sw t0, 60(sp)\n"
"    lla t1, classb_cpu_saved_sp\n"
"    sw sp, 0(t1)\n"
"    li t0, 0x55555555\n"
"    add x0, t0, t0\n"
"    or t1, x0, x0\n"
"    bnez t1, classb_cpu_fail\n"
"    CLASSB_FILL 0x55555555\n"
"    CLASSB_CHAIN 0x55555555\n"
"    CLASSB_FILL 0xAAAAAAAA\n"
"    CLASSB_CHAIN 0xAAAAAAAA\n"
"    CLASSB_FILL 0x00000000\n"
"    CLASSB_CHAIN 0x00000000\n"
"    CLASSB_FILL 0xFFFFFFFF\n"
"    CLASSB_CHAIN 0xFFFFFFFF\n"
"    lla t0, classb_cpu_saved_sp\n"
"    lw sp, 0(t0)\n"
"    li a0, 0x0000A5C3\n"
"    j classb_cpu_restore\n"
"classb_cpu_fail:\n"
"    lla t0, classb_cpu_saved_sp\n"
"    lw sp, 0(t0)\n"
"    li a0, 0x00000101\n"
"classb_cpu_restore:\n"
"    lw ra, 0(sp)\n    lw gp, 4(sp)\n    lw tp, 8(sp)\n"
"    lw s0, 12(sp)\n   lw s1, 16(sp)\n   lw s2, 20(sp)\n"
"    lw s3, 24(sp)\n   lw s4, 28(sp)\n   lw s5, 32(sp)\n"
"    lw s6, 36(sp)\n   lw s7, 40(sp)\n   lw s8, 44(sp)\n"
"    lw s9, 48(sp)\n   lw s10, 52(sp)\n  lw s11, 56(sp)\n"
"    lw t0, 60(sp)\n"
"    andi t0, t0, " BAO_STATUS_IE_IMM "\n"
"    csrs " BAO_CSR_STATUS ", t0\n"
"    addi sp, sp, 64\n"
"    ret\n"
"    .size classb_cpu_test, . - classb_cpu_test\n"

/* Program counter test: three probes at three places in the image */
"    .globl classb_pc_test\n"
"    .type classb_pc_test, @function\n"
"classb_pc_test:\n"
"    mv t2, ra\n"
"    li a0, 0\n"
"    jal ra, classb_pc_probe_a\n"
"    jal ra, classb_pc_probe_b\n"
"    jal ra, classb_pc_probe_c\n"
"    mv ra, t2\n"
"    ret\n"
"    .size classb_pc_test, . - classb_pc_test\n"
".macro CLASSB_PROBE name, value\n"
"    .section .text.classb_pc_\\name, \"ax\", @progbits\n"
"    .type classb_pc_probe_\\name, @function\n"
"classb_pc_probe_\\name:\n"
"classb_pc_here_\\name:\n"
"    auipc t0, 0\n"
"    lui t1, %hi(classb_pc_here_\\name)\n"
"    addi t1, t1, %lo(classb_pc_here_\\name)\n"
"    bne t0, t1, 1f\n"
"    li t1, \\value\n"
"    add a0, a0, t1\n"
"1:  ret\n"
"    .size classb_pc_probe_\\name, . - classb_pc_probe_\\name\n"
".endm\n"
"    CLASSB_PROBE a, 0x1111\n"
"    CLASSB_PROBE b, 0x2222\n"
"    CLASSB_PROBE c, 0x4444\n"

/*
 * March C over a RAM range from registers only, safe on the live stack.
 * A backup pointer saves and restores the range.
 * up(w p) up(r p, w ~p) up(r ~p, w p)
 * down(r p, w ~p) down(r ~p, w p) down(r p)
 */
"    .section .text.classb_ram, \"ax\", @progbits\n"
"    .globl classb_ram_block_test\n"
"    .type classb_ram_block_test, @function\n"
"classb_ram_block_test:\n"
"    csrrci a5, " BAO_CSR_STATUS ", " BAO_STATUS_IE_IMM "\n"
"    beqz a2, 2f\n"
"    mv t0, a0\n"
"    mv t1, a2\n"
"1:  lw t2, 0(t0)\n"
"    sw t2, 0(t1)\n"
"    addi t0, t0, 4\n"
"    addi t1, t1, 4\n"
"    bltu t0, a1, 1b\n"
"2:\n"
"    not a4, a3\n"
"    mv t0, a0\n"
"3:  sw a3, 0(t0)\n"
"    addi t0, t0, 4\n"
"    bltu t0, a1, 3b\n"
"    mv t0, a0\n"
"4:  lw t2, 0(t0)\n"
"    bne t2, a3, classb_ram_fail\n"
"    sw a4, 0(t0)\n"
"    addi t0, t0, 4\n"
"    bltu t0, a1, 4b\n"
"    mv t0, a0\n"
"5:  lw t2, 0(t0)\n"
"    bne t2, a4, classb_ram_fail\n"
"    sw a3, 0(t0)\n"
"    addi t0, t0, 4\n"
"    bltu t0, a1, 5b\n"
"    mv t0, a1\n"
"6:  addi t0, t0, -4\n"
"    lw t2, 0(t0)\n"
"    bne t2, a3, classb_ram_fail\n"
"    sw a4, 0(t0)\n"
"    bgtu t0, a0, 6b\n"
"    mv t0, a1\n"
"7:  addi t0, t0, -4\n"
"    lw t2, 0(t0)\n"
"    bne t2, a4, classb_ram_fail\n"
"    sw a3, 0(t0)\n"
"    bgtu t0, a0, 7b\n"
"    mv t0, a1\n"
"8:  addi t0, t0, -4\n"
"    lw t2, 0(t0)\n"
"    bne t2, a3, classb_ram_fail\n"
"    bgtu t0, a0, 8b\n"
"    li t1, 0x0000A5C3\n"
"    j classb_ram_done\n"
"classb_ram_fail:\n"
"    li t1, 0x00000103\n"
"classb_ram_done:\n"
"    beqz a2, 10f\n"
"    mv t0, a0\n"
"    mv a4, a2\n"
"9:  lw t2, 0(a4)\n"
"    sw t2, 0(t0)\n"
"    addi t0, t0, 4\n"
"    addi a4, a4, 4\n"
"    bltu t0, a1, 9b\n"
"10:\n"
"    andi a5, a5, " BAO_STATUS_IE_IMM "\n"
"    csrs " BAO_CSR_STATUS ", a5\n"
"    mv a0, t1\n"
"    ret\n"
"    .size classb_ram_block_test, . - classb_ram_block_test\n"
"    .option pop\n"
"    .text\n"
);

static uint32_t classb_ram_backup[CLASSB_RAM_BLOCK_WORDS]
    __attribute__((aligned(CLASSB_RAM_BLOCK_WORDS * 4)));

typedef struct {
    uint32_t ram_region;
    uint32_t ram_cursor;
    uint32_t ram_pattern;
    uint32_t flash_offset;
    uint32_t flash_crc;
    uint32_t flash_reference;
    uint32_t clock_started;
    uint32_t clock_last_tick;
    uint32_t clock_last_ms;
} classb_state_t;

static classb_state_t classb_s;
static classb_state_t classb_s_inv;

static uint32_t classb_flow;
static uint32_t classb_flow_inv;

static const uint32_t classb_crc_nibble[16] = {
    0x00000000u, 0x1DB71064u, 0x3B6E20C8u, 0x26D930ACu,
    0x76DC4190u, 0x6B6B51F4u, 0x4DB26158u, 0x5005713Cu,
    0xEDB88320u, 0xF00F9344u, 0xD6D6A3E8u, 0xCB61B38Cu,
    0x9B64C2B0u, 0x86D3D2D4u, 0xA00AE278u, 0xBDBDF21Cu
};

static inline uint32_t classb_crc32_update(uint32_t crc,
                                           const volatile uint8_t *p,
                                           uint32_t len)
{
    while (len--) {
        crc ^= *p++;
        crc = (crc >> 4) ^ classb_crc_nibble[crc & 0x0Fu];
        crc = (crc >> 4) ^ classb_crc_nibble[crc & 0x0Fu];
    }
    return crc;
}

static inline void classb_state_seal(void)
{
    const uint32_t *s = (const uint32_t *)&classb_s;
    uint32_t *inv = (uint32_t *)&classb_s_inv;
    uint32_t i;

    for (i = 0; i < sizeof(classb_s) / 4u; i++) {
        inv[i] = ~s[i];
    }
}

static inline uint32_t classb_state_check(void)
{
    const uint32_t *s = (const uint32_t *)&classb_s;
    const uint32_t *inv = (const uint32_t *)&classb_s_inv;
    uint32_t ok = 1;
    uint32_t i;

    for (i = 0; i < sizeof(classb_s) / 4u; i++) {
        if ((s[i] ^ inv[i]) != 0xFFFFFFFFu) {
            ok = 0;
        }
    }
    if (classb_inject & CLASSB_INJECT_STATE) {
        ok = 0;
    }
    classb_flow_inv -= CLASSB_ID_STATE;
    return ok ? CLASSB_OK : CLASSB_ERR_STATE;
}

static inline void classb_flow_enter(uint32_t id)
{
    classb_flow += id;
}

static inline void classb_flow_exit(uint32_t id)
{
    classb_flow_inv -= id;
}

static inline void classb_check(uint32_t r)
{
    if (r != CLASSB_OK) {
        classb_last_fault = r;
        classb_fail_safe(r);
    }
}

/* RAM regions under test: .data with .bss, then the main stack */

static inline uint32_t classb_ram_region_start(uint32_t region)
{
    return region == 0u ? (uint32_t)(uintptr_t)_data_start
                        : (uint32_t)(uintptr_t)_main_stack_bottom;
}

static inline uint32_t classb_ram_region_end(uint32_t region)
{
    uint32_t end = region == 0u ? (uint32_t)(uintptr_t)_bss_end
                                : (uint32_t)(uintptr_t)_main_stack_top;

    return (end + CLASSB_BLOCK_BYTES - 1u) & ~(CLASSB_BLOCK_BYTES - 1u);
}

static inline uint32_t classb_ram_step(void)
{
    uint32_t *blk = (uint32_t *)(uintptr_t)classb_s.ram_cursor;
    uint32_t *end = blk + CLASSB_RAM_BLOCK_WORDS;
    uint32_t *backup = (blk == classb_ram_backup) ? 0 : classb_ram_backup;
    uint32_t r = classb_ram_block_test(blk, end, backup,
                                       classb_s.ram_pattern);

    classb_s.ram_cursor += CLASSB_BLOCK_BYTES;
    if (classb_s.ram_cursor >= classb_ram_region_end(classb_s.ram_region)) {
        classb_s.ram_region ^= 1u;
        classb_s.ram_cursor = classb_ram_region_start(classb_s.ram_region);
        if (classb_s.ram_region == 0u) {
            classb_s.ram_pattern = classb_s.ram_pattern ? 0u : 0x55555555u;
            classb_ram_cycles++;
        }
    }
    return r;
}

static inline uint32_t classb_run_ram(void)
{
    uint32_t r = classb_ram_step();

    if (classb_inject & CLASSB_INJECT_RAM) {
        r = CLASSB_ERR_RAM;
    }
    classb_flow_exit(CLASSB_ID_RAM);
    return r;
}

/* Program memory: the image after the signature block */

static inline uint32_t classb_image_length(void)
{
    return (uint32_t)(_image_end - _program_start) - CLASSB_IMAGE_SKIP;
}

static inline uint32_t classb_image_crc_full(void)
{
    const volatile uint8_t *base =
        (const volatile uint8_t *)_program_start + CLASSB_IMAGE_SKIP;

    return classb_crc32_update(0xFFFFFFFFu, base, classb_image_length())
           ^ 0xFFFFFFFFu;
}

static inline uint32_t classb_run_flash(void)
{
    const volatile uint8_t *base =
        (const volatile uint8_t *)_program_start + CLASSB_IMAGE_SKIP;
    uint32_t len = classb_image_length();
    uint32_t to = classb_s.flash_offset + CLASSB_FLASH_CHUNK_BYTES;
    uint32_t r = CLASSB_OK;

    if (to > len) {
        to = len;
    }
    classb_s.flash_crc = classb_crc32_update(classb_s.flash_crc,
                                             base + classb_s.flash_offset,
                                             to - classb_s.flash_offset);
    classb_s.flash_offset = to;

    if (to >= len) {
        uint32_t crc = classb_s.flash_crc ^ 0xFFFFFFFFu;

        if (classb_inject & CLASSB_INJECT_FLASH) {
            crc ^= 1u;
        }
        if (crc != classb_s.flash_reference) {
            r = CLASSB_ERR_FLASH;
        }
        classb_s.flash_offset = 0;
        classb_s.flash_crc = 0xFFFFFFFFu;
        classb_flash_cycles++;
    }
    classb_flow_exit(CLASSB_ID_FLASH);
    return r;
}

static inline void classb_stack_init(void)
{
    volatile uint32_t *c = (volatile uint32_t *)(uintptr_t)_main_stack_bottom;
    uint32_t i;

    for (i = 0; i < CLASSB_STACK_CANARY_WORDS; i++) {
        c[i] = CLASSB_CANARY ^ i;
    }
}

static inline uint32_t classb_stack_check(void)
{
    volatile uint32_t *c = (volatile uint32_t *)(uintptr_t)_main_stack_bottom;
    uint32_t ok = 1;
    uint32_t i;

    for (i = 0; i < CLASSB_STACK_CANARY_WORDS; i++) {
        if (c[i] != (CLASSB_CANARY ^ i)) {
            ok = 0;
        }
    }
    if (classb_inject & CLASSB_INJECT_STACK) {
        ok = 0;
    }
    classb_flow_exit(CLASSB_ID_STACK);
    return ok ? CLASSB_OK : CLASSB_ERR_STACK;
}

static inline uint32_t classb_run_cpu(void)
{
    uint32_t r = classb_cpu_test();

    if (classb_inject & CLASSB_INJECT_CPU) {
        r = CLASSB_ERR_CPU;
    }
    classb_flow_exit(CLASSB_ID_CPU);
    return r;
}

static inline uint32_t classb_run_pc(void)
{
    uint32_t sig = classb_pc_test();

    if (classb_inject & CLASSB_INJECT_PC) {
        sig ^= 1u;
    }
    classb_flow_exit(CLASSB_ID_PC);
    return (sig == CLASSB_PC_SIGNATURE) ? CLASSB_OK : CLASSB_ERR_PC;
}

/*
 * Clock test against the RTC, the first tick only sets the start.
 * Fails if the ticks stop.
 */
static inline uint32_t classb_run_clock(void)
{
    uint32_t tick = rtc_get_time();
    uint32_t now = (uint32_t)millis();
    uint32_t want = CLASSB_CLOCK_EXPECTED_MS;
    uint32_t slack = (want * CLASSB_CLOCK_TOL_PCT) / 100u;
    uint32_t r = CLASSB_OK;

    if (!classb_s.clock_started) {
        if (tick != classb_s.clock_last_tick) {
            classb_s.clock_started = 1u;
            classb_s.clock_last_tick = tick;
            classb_s.clock_last_ms = now;
        } else if (want != 0u && now - classb_s.clock_last_ms > 3u * want) {
            r = CLASSB_ERR_CLOCK;
        }
    } else if (tick - classb_s.clock_last_tick >= CLASSB_CLOCK_TICKS) {
        uint32_t ms = now - classb_s.clock_last_ms;

        classb_clock_last_ms = ms;
        if (want != 0u && (ms < want - slack || ms > want + slack)) {
            r = CLASSB_ERR_CLOCK;
        }
        classb_s.clock_last_tick = tick;
        classb_s.clock_last_ms = now;
    } else if (want != 0u && now - classb_s.clock_last_ms > 3u * want) {
        r = CLASSB_ERR_CLOCK;
    }
    if (classb_inject & CLASSB_INJECT_CLOCK) {
        r = CLASSB_ERR_CLOCK;
    }
    classb_flow_exit(CLASSB_ID_CLOCK);
    return r;
}

/* Once, before the main loop: every test in full, then the watchdog. */
static inline void classb_startup(void)
{
    uint32_t region;
    uint32_t at;

    classb_check(classb_cpu_test());
    classb_check((classb_pc_test() == CLASSB_PC_SIGNATURE)
                 ? CLASSB_OK : CLASSB_ERR_PC);

    for (region = 0; region < 2u; region++) {
        for (at = classb_ram_region_start(region);
             at < classb_ram_region_end(region);
             at += CLASSB_BLOCK_BYTES) {
            uint32_t *blk = (uint32_t *)(uintptr_t)at;

            classb_check(classb_ram_block_test(
                blk, blk + CLASSB_RAM_BLOCK_WORDS,
                (blk == classb_ram_backup) ? 0 : classb_ram_backup, 0u));
        }
    }

    classb_image_crc = classb_image_crc_full();
    classb_stack_init();
    rtc_set_divider(CLASSB_RTC_DIVIDER);
    rtc_start();

    classb_s.ram_region = 0u;
    classb_s.ram_cursor = classb_ram_region_start(0u);
    classb_s.ram_pattern = 0u;
    classb_s.flash_offset = 0u;
    classb_s.flash_crc = 0xFFFFFFFFu;
    classb_s.flash_reference = classb_image_crc;
    classb_s.clock_started = 0u;
    classb_s.clock_last_tick = rtc_get_time();
    classb_s.clock_last_ms = (uint32_t)millis();
    classb_state_seal();

    wdt_start(CLASSB_WATCHDOG_MS);
}

/* One slice of every test. Feeds the watchdog only if all of them pass. */
static inline void classb_run(void)
{
    classb_flow = 0u;
    classb_flow_inv = 0xFFFFFFFFu;

    classb_flow_enter(CLASSB_ID_STATE);
    classb_check(classb_state_check());

    classb_flow_enter(CLASSB_ID_CPU);
    classb_check(classb_run_cpu());

    classb_flow_enter(CLASSB_ID_PC);
    classb_check(classb_run_pc());

    classb_flow_enter(CLASSB_ID_RAM);
    classb_check(classb_run_ram());

    classb_flow_enter(CLASSB_ID_FLASH);
    classb_check(classb_run_flash());

    classb_flow_enter(CLASSB_ID_STACK);
    classb_check(classb_stack_check());

    classb_flow_enter(CLASSB_ID_CLOCK);
    classb_check(classb_run_clock());

    classb_state_seal();

    if (classb_inject & CLASSB_INJECT_FLOW) {
        classb_flow += 1u;
    }
    if (classb_flow != CLASSB_ID_EVERY_RUN
        || (classb_flow ^ classb_flow_inv) != 0xFFFFFFFFu) {
        classb_last_fault = CLASSB_ERR_FLOW;
        classb_fail_safe(CLASSB_ERR_FLOW);
    }

    wdt_feed();
}

#endif
