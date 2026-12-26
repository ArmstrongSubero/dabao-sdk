/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Shows that the boot chain block works
 * Closes one page of its own SRAM and tries a load and a store there.
 * It never touches the boot chain.
 *
 * Wiring
 *   PB14 --> USB serial RX
 */

#include "bao.h"
#include "hardware/irq.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/timer.h"

#define MPP         0x1800u
#define MPRV        0x20000u
#define OPEN        0xDFu
#define READ_ONLY   0xDBu

#define LOAD_FAULT  13u
#define STORE_FAULT 15u

#define SRAM_ENTRY  (SRAM_BASE >> 22)

// First table, in the image
extern const uint32_t _sram_guard[1024];

static uint32_t root[1024] __attribute__((aligned(4096)));
static uint32_t leaf[1024] __attribute__((aligned(4096)));
static uint32_t page[1024] __attribute__((aligned(4096)));

typedef struct {
    uint32_t load;
    uint32_t load_at;
    uint32_t store;
    uint32_t store_at;
    uint32_t lifted;
    bool on;
} trial_t;

static trial_t in_main;
static trial_t in_irq;
static volatile bool irq_ran;
static int failed;

static void result(const char *what, bool ok)
{
    if (!ok)
        failed++;

    mini_printf("%s  %s\r\n", ok ? "PASS" : "FAIL", what);
}

static bool block_on(void)
{
    uint32_t state;

    __asm__ volatile ("csrr %0, mstatus" : "=r"(state));

    return (state & MPRV) != 0 && (state & MPP) != MPP;
}

static void use_table(uint32_t satp)
{
    __asm__ volatile ("csrw satp, %0\n sfence.vma" :: "r"(satp) : "memory");
}

// Load one word, or store one. Returns mcause if it was stopped, or 0.
static uint32_t attempt(bool store, volatile uint32_t *where, uint32_t *fault_at)
{
    uint32_t vector;
    uint32_t cause = 0;
    uint32_t at = 0;
    uint32_t word = 0;

    __asm__ volatile (
        "la     %[vector], 1f               \n"
        "csrrw  %[vector], mtvec, %[vector] \n"
        "beqz   %[store], 3f                \n"
        "sw     zero, 0(%[where])           \n"
        "j      2f                          \n"
        "3:                                 \n"
        "lw     %[word], 0(%[where])        \n"
        "j      2f                          \n"
        ".balign 4                          \n"
        "1:                                 \n"
        "li     %[word], 0x1800             \n"
        "csrc   mstatus, %[word]            \n"
        "csrr   %[cause], mcause            \n"
        "csrr   %[at], mtval                \n"
        "2:                                 \n"
        "csrw   mtvec, %[vector]            \n"
        : [vector] "=&r"(vector), [cause] "+&r"(cause), [at] "+&r"(at),
          [word] "+&r"(word)
        : [store] "r"((uint32_t)store), [where] "r"(where)
        : "memory");

    *fault_at = at;

    return cause;
}

// What an SDK driver does for a listed register
static uint32_t read_lifted(volatile uint32_t *where)
{
    uint32_t word;

    __asm__ volatile ("csrc mstatus, %0" :: "r"(MPRV) : "memory");
    word = *where;
    __asm__ volatile ("csrs mstatus, %0" :: "r"(MPRV) : "memory");

    return word;
}

static void trial(trial_t *t)
{
    uint32_t state = critical_enter();
    uint32_t before;

    t->on = block_on();
    __asm__ volatile ("csrr %0, satp" : "=r"(before));

    use_table(0x80000000u | ((uint32_t)root >> 12));
    t->load = attempt(false, &page[3], &t->load_at);
    t->store = attempt(true, &page[5], &t->store_at);
    t->lifted = read_lifted(&page[7]);
    use_table(before);

    critical_exit(state);
}

static bool trial_ok(const trial_t *t)
{
    return t->load == LOAD_FAULT && t->load_at == (uint32_t)&page[3] &&
           t->store == STORE_FAULT && t->store_at == (uint32_t)&page[5] &&
           t->lifted == 0xBA0C0007u;
}

static void on_tick(uint32_t events)
{
    (void)events;

    TICKTIMER_EV_ENABLE = 0;
    trial(&in_irq);
    irq_ran = true;
}

// The entry the core finds for a 4 KB page, looked up the way it does
static uint32_t entry_of(uint32_t number)
{
    uint32_t entry = _sram_guard[number >> 10];

    if ((entry & 1u) == 0 || (entry & 0xEu) != 0)
        return entry;

    return ((const uint32_t *)((entry >> 10) << 12))[number & 0x3FFu];
}

static uint32_t wrong_pages(uint32_t first, uint32_t last, uint32_t flags)
{
    uint32_t wrong = 0;

    for (uint32_t n = first; n <= last; n++) {
        uint32_t entry = entry_of(n);

        if (flags == 0)
            wrong += entry != 0;
        else
            wrong += (entry & 0x3FFu) != flags;
    }

    return wrong;
}

static void check_tables(void)
{
    uint32_t satp;

    __asm__ volatile ("csrr %0, satp" : "=r"(satp));
    result("the page tables of this image are in use",
           satp == (0x80000000u | ((uint32_t)_sram_guard >> 12)));

    // Page numbers, an address without its last three digits
    result("the RRAM controller is closed",
           wrong_pages(0x40000, 0x4000F, 0) == 0);
    result("the boot chain registers are closed",
           wrong_pages(0x40040, 0x40042, 0) == 0 &&
           wrong_pages(0x40044, 0x40062, 0) == 0 &&
           wrong_pages(0x40064, 0x4007F, 0) == 0);
    result("boot0 and boot1 are closed",
           wrong_pages(0x60000, 0x6005F, 0) == 0);
    result("the counters and key slots are closed",
           wrong_pages(0x603DA, 0x603FF, 0) == 0);
    result("the rest of the RRAM is read only",
           wrong_pages(0x60060, 0x603D9, READ_ONLY) == 0);
    result("nothing is open next to SRAM",
           wrong_pages(0x60400, 0x60FFF, 0) == 0 &&
           wrong_pages(0x61400, 0x6FFFF, 0) == 0);
}

// The tables in the image, with one page of SRAM closed
static bool build_copy(void)
{
    uint32_t base = SRAM_ENTRY << 22;
    uint32_t wrong = 0;

    for (uint32_t i = 0; i < 1024; i++) {
        root[i] = _sram_guard[i];
        leaf[i] = (((base >> 12) + i) << 10) | OPEN;
        page[i] = 0xBA0C0000u + i;
    }

    root[SRAM_ENTRY] = ((uint32_t)leaf >> 12 << 10) | 1u;
    leaf[((uint32_t)page - base) >> 12] = 0;

    for (uint32_t i = 0; i < 1024; i++)
        wrong += i != SRAM_ENTRY && root[i] != _sram_guard[i];

    return wrong == 0;
}

int main(void)
{
    uint32_t wrong = 0;

    bao_init();
    mini_printf("\r\nguard_check\r\n");

    check_tables();

    if (!build_copy()) {
        result("copy of the tables", false);
        for (;;) { }
    }

    trial(&in_main);
    result("the block is on in main", in_main.on);
    result("a load and a store to a closed page are stopped", trial_ok(&in_main));

    irq_init();
    irq_set_handler(IRQ_TICKTIMER, on_tick);
    TICKTIMER_MSLEEP_TARGET1 = 0;
    TICKTIMER_MSLEEP_TARGET0 = 0;
    TICKTIMER_EV_ENABLE = 1;
    irq_enable(IRQ_TICKTIMER);
    delay_ms(5);

    result("the block is on in an interrupt", irq_ran && in_irq.on);
    result("and stops the same two there", irq_ran && trial_ok(&in_irq));
    result("the block is on after the interrupt", block_on());

    for (uint32_t i = 0; i < 1024; i++)
        wrong += page[i] != 0xBA0C0000u + i;
    result("the closed page kept its contents", wrong == 0);

    mini_printf("RESULT: %s (%d failed)\r\n", failed ? "FAIL" : "PASS", failed);

    for (;;) { }
}
