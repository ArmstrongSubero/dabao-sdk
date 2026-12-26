/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * bao_forbidden.h
 * Regions a program must not touch
 *
 * A read of the RRAM controller at 0x40000000 has already bricked a board,
 * and there is no way to recover one. Constant addresses fail the build,
 * others are refused at run time, and crt0.S closes the regions with the MMU.
 */

#ifndef BAO_FORBIDDEN_H
#define BAO_FORBIDDEN_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The regions */

/*
 * RRAM controller. A read here can brick the board and offset 0xF0 erases
 * the whole RRAM. Repeats every 4 KB up to 0x40010000.
 */
#define BAO_FORBID_RRC_BASE     0x40000000UL
#define BAO_FORBID_RRC_END      0x40010000UL

/*
 * Boot chain registers, clocks, watchdog, event controller, tamper sensors,
 * always on block and RTC
 */
#define BAO_FORBID_REGS_BASE    0x40040000UL
#define BAO_FORBID_REGS_END     0x40080000UL

/* One way counters, never read or write these */
#define BAO_FORBID_CTR_BASE     0x603DB000UL
#define BAO_FORBID_CTR_END      0x603DC000UL

/* Key slots and access control */
#define BAO_FORBID_SEC_BASE     0x603DA000UL
#define BAO_FORBID_SEC_END      0x60400000UL

/* boot0 and boot1, a write here bricks the board */
#define BAO_FORBID_BOOT_BASE    0x60000000UL
#define BAO_FORBID_BOOT_END     0x60060000UL

#define BAO_IN_RANGE(a, lo, hi) ((uint32_t)(a) >= (lo) && (uint32_t)(a) < (hi))

/* The registers of the two ATimers, open to applications */
#define BAO_ATIMER_REG(a)                                       \
    (BAO_IN_RANGE((a), 0x40043000UL, 0x40043028UL)  ||  \
     BAO_IN_RANGE((a), 0x40063000UL, 0x40063028UL))

#define BAO_ADDR_FORBIDDEN(a)                                   \
    (BAO_IN_RANGE((a), BAO_FORBID_RRC_BASE,  BAO_FORBID_RRC_END)  ||  \
     (BAO_IN_RANGE((a), BAO_FORBID_REGS_BASE, BAO_FORBID_REGS_END) && \
      !BAO_ATIMER_REG(a))                                         ||  \
     BAO_IN_RANGE((a), BAO_FORBID_CTR_BASE,  BAO_FORBID_CTR_END)  ||  \
     BAO_IN_RANGE((a), BAO_FORBID_SEC_BASE,  BAO_FORBID_SEC_END)  ||  \
     BAO_IN_RANGE((a), BAO_FORBID_BOOT_BASE, BAO_FORBID_BOOT_END))

/* Guarded access */

/*
 * Build error for a constant address, refused at run time otherwise.
 * Needs -Os or higher to catch constants.
 */
extern void bao_forbidden_address(void)
    __attribute__((error(
        "This address is in a region that permanently destroys the part. "
        "Reading the RRAM controller configuration at 0x40000000, the boot "
        "chain registers at 0x40040000, the one way counters at 0x603DB000, "
        "the security region at 0x603DA000, or the boot chain below "
        "0x60060000, trips a tamper counter that "
        "cannot be cleared. boot1 refuses to boot afterwards. The board is "
        "not recoverable.")));

int  bao_guard_violation(uint32_t addr, int is_write);

#define BAO_READ32(addr)                                            \
    ({                                                              \
        uint32_t _a = (uint32_t)(addr);                             \
        if (__builtin_constant_p(_a) && BAO_ADDR_FORBIDDEN(_a))     \
            bao_forbidden_address();                                \
        (BAO_ADDR_FORBIDDEN(_a) && bao_guard_violation(_a, 0))      \
            ? 0u : *(volatile uint32_t *)_a;                        \
    })

#define BAO_WRITE32(addr, val)                                      \
    do {                                                            \
        uint32_t _a = (uint32_t)(addr);                             \
        if (__builtin_constant_p(_a) && BAO_ADDR_FORBIDDEN(_a))     \
            bao_forbidden_address();                                \
        if (!(BAO_ADDR_FORBIDDEN(_a) && bao_guard_violation(_a, 1))) \
            *(volatile uint32_t *)_a = (uint32_t)(val);             \
    } while (0)

/* The exceptions */

/*
 * Registers the SDK drivers may use.
 * First address, last address, read allowed, write allowed.
 */
#define BAO_EXCEPTIONS(X, a)                                                 \
    /* wdt.c, the watchdog and its lock */                                   \
    X(a, 0x40041000UL, 0x40041014UL, 1, 1)                                   \
    X(a, 0x40041C00UL, 0x40041C00UL, 0, 1)                                   \
    /* rtc.c, the RTC and its 1 Hz divider */                                \
    X(a, 0x40061000UL, 0x4006101CUL, 1, 1)                                   \
    X(a, 0x40060004UL, 0x40060004UL, 0, 1)                                   \
    /* power.c, wake mask, regulators in power down, power down key */       \
    X(a, 0x40060008UL, 0x40060008UL, 0, 1)                                   \
    X(a, 0x40060018UL, 0x40060018UL, 0, 1)                                   \
    X(a, 0x40060044UL, 0x40060044UL, 0, 1)                                   \
    /* bio.c, the BIO clock. CGUSET is used by pke.c as well */              \
    X(a, 0x40040014UL, 0x40040014UL, 0, 1)                                   \
    X(a, 0x4004002CUL, 0x4004002CUL, 0, 1)                                   \
    /* forbidden.c, bao_software_reset */                                    \
    X(a, 0x40040080UL, 0x40040080UL, 0, 1)                                   \
    /* pke.c, the PKE clock. CGUSEC, CGUSEL0, CGUFDPKE */                    \
    X(a, 0x40040000UL, 0x40040000UL, 1, 1)                                   \
    X(a, 0x40040010UL, 0x40040010UL, 1, 1)                                   \
    X(a, 0x40040034UL, 0x40040034UL, 1, 1)                                   \
    /* pke.c, the frequency sensors */                                       \
    X(a, 0x40040040UL, 0x40040050UL, 1, 0)                                   \
    /* pke.c, PLL1. IPCARIPFLOW, IPCLPEN, IPCPLLMN, IPCPLLQ */               \
    X(a, 0x40040090UL, 0x40040090UL, 0, 1)                                   \
    X(a, 0x40040098UL, 0x40040098UL, 1, 1)                                   \
    X(a, 0x400400A0UL, 0x400400A0UL, 1, 0)                                   \
    X(a, 0x400400A8UL, 0x400400A8UL, 1, 1)

/*
 * Read the serial number, words 0 to 7, or the UUID, words 8 to 15.
 * Any other word reads 0.
 */
uint32_t bao_public_slot(uint32_t word);

/* For the SDK's own drivers, which define BAO_DRIVER before the include */
#ifdef BAO_DRIVER

#define BAO_LISTED_READ(a, first, last, rd, wr)                 \
    || ((rd) && (a) >= (first) && (a) <= (last))
#define BAO_LISTED_WRITE(a, first, last, rd, wr)                \
    || ((wr) && (a) >= (first) && (a) <= (last))

#define BAO_DRIVER_READ32(addr)                                 \
    ({                                                          \
        _Static_assert((0 BAO_EXCEPTIONS(BAO_LISTED_READ, (addr))) && \
                       ((addr) & 3u) == 0,                      \
            "this register may not be read, see the list in bao_forbidden.h"); \
        bao_open_read32(addr);                                  \
    })

#define BAO_DRIVER_WRITE32(addr, val)                           \
    do {                                                        \
        _Static_assert((0 BAO_EXCEPTIONS(BAO_LISTED_WRITE, (addr))) && \
                       ((addr) & 3u) == 0,                      \
            "this register may not be written, see the list in bao_forbidden.h"); \
        bao_open_write32((addr), (val));                        \
    } while (0)

#ifdef BAO_MMU_MACHINE_SIDE

/* The sandbox runs its drivers under page tables that map their pages */
static inline uint32_t bao_open_read32(uint32_t addr)
{
    return *(volatile uint32_t *)(uintptr_t)addr;
}

static inline void bao_open_write32(uint32_t addr, uint32_t val)
{
    *(volatile uint32_t *)(uintptr_t)addr = val;
}

#else

/*
 * MPRV keeps the block on and MIE is the interrupt enable. Both go off for
 * the one access.
 */
#define BAO_OPEN_BITS   0x20008u

static inline __attribute__((always_inline)) uint32_t bao_open_read32(uint32_t addr)
{
    uint32_t state;
    uint32_t val;

    __asm__ volatile (
        "csrrc  %[state], mstatus, %[bits]  \n"
        "lw     %[val], 0(%[addr])          \n"
        "csrw   mstatus, %[state]           \n"
        : [state] "=&r" (state), [val] "=&r" (val)
        : [addr] "r" (addr), [bits] "r" (BAO_OPEN_BITS)
        : "memory");
    return val;
}

static inline __attribute__((always_inline)) void bao_open_write32(uint32_t addr, uint32_t val)
{
    uint32_t state;

    __asm__ volatile (
        "csrrc  %[state], mstatus, %[bits]  \n"
        "sw     %[val], 0(%[addr])          \n"
        "csrw   mstatus, %[state]           \n"
        : [state] "=&r" (state)
        : [addr] "r" (addr), [val] "r" (val), [bits] "r" (BAO_OPEN_BITS)
        : "memory");
}

#endif /* BAO_MMU_MACHINE_SIDE */

#endif /* BAO_DRIVER */

#ifdef __cplusplus
}
#endif

#endif /* BAO_FORBIDDEN_H */
