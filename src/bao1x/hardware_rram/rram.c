/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * ReRAM driver for the Baochip-1x
 * Based on the Xous bao1x-hal rram.rs by bunnie/CrossBar.
 *
 * Write sequence for a page
 *   1. Write 4 x 64-bit words to the target
 *   2. Switch RRC to command mode
 *   3. Write 0x5200, load buffer
 *   4. Write 0x9528, commit
 *   5. Switch RRC back to normal mode
 *   6. Flush the data cache
 *   7. Read back and verify
 *
 * The page goes to the last RRAM address touched. Steps 1 to 5 run with
 * interrupts off, and 2 to 5 from the instruction cache, or the write can
 * land in boot0 or boot1 and brick the chip.
 */

/* Keeps the guard macros in rram.h off the functions below */
#define RRAM_DRIVER_IMPL
#include "hardware/rram.h"
#include "hardware/regs/addressmap.h"
#include "hardware/regs/pmu.h"
#include "bao/platform.h"
#include "sevs_runtime.h"

#define RRC_LOAD_BUFFER     0x5200
#define RRC_WRITE_BUFFER    0x9528
/* Access control bits, set on every write as Xous does. Never read RRC_CR. */
#define RRC_CR_SECURITY     0xFC00u
#define RRC_CR_NORMAL       (RRC_CR_SECURITY | 0x0u)
#define RRC_CR_WRITE_CMD    (RRC_CR_SECURITY | 0x2u)

#define RRAM_WRITE_RETRIES  2

#define MSTATUS_MPRV        0x20000u

static void cache_flush(void)
{
    __asm__ volatile (
        "fence.i\n"
        ".word 0x500F\n"
        "nop\n"
        "nop\n"
        "nop\n"
        "nop\n"
        ::: "memory"
    );
}

/** @brief Read bytes from ReRAM into a buffer.
 *  @param[in] addr ReRAM byte address, from RRAM_PROGRAM_BASE up to RRAM_USER_TOP.
 *  @param[out] buf Destination buffer.
 *  @param[in] len Number of bytes to read.
 *  @req REQ-DABAO-RRAM-0001 */
void rram_read(uint32_t addr, uint8_t *buf, uint32_t len)
{
    SEVS_REQUIRE_NOT_NULL(buf);
    if (len == 0)
        return;
    if (addr < RRAM_PROGRAM_BASE || addr >= RRAM_USER_TOP ||
        len > RRAM_USER_TOP - addr) {
        SEVS_ASSERT(0);   /* boot0, boot1, a counter or a key slot */
        return;
    }
    /* Flush cache first to get fresh data */
    cache_flush();
    for (uint32_t i = 0; i < len; i++)
        buf[i] = *(volatile uint8_t *)(uintptr_t)(addr + i);
}

/*
 * Steps 2 to 5. The first pass only loads the code into the cache, the
 * second one writes. Keep the nops, they give the controller time.
 */
static void page_commands(uint32_t page_addr)
{
    uint32_t scratch[2];
    volatile uint32_t *cr = &scratch[0];
    volatile uint32_t *page = &scratch[1];
    uint32_t pass = 2;

    __asm__ volatile (
        "1:                          \n"
        "sw     %[cmd], 0(%[cr])     \n"
        "fence                       \n"
        "sw     %[load], 0(%[page])  \n"
        "fence                       \n"
        "sw     %[write], 0(%[page]) \n"
        "fence                       \n"
        ".rept  64                   \n"
        "nop                         \n"
        ".endr                       \n"
        "sw     %[normal], 0(%[cr])  \n"
        "fence                       \n"
        "mv     %[cr], %[rrc]        \n"
        "mv     %[page], %[target]   \n"
        "addi   %[pass], %[pass], -1 \n"
        "bnez   %[pass], 1b          \n"
        ".rept  16                   \n"
        "nop                         \n"
        ".endr                       \n"
        : [cr] "+&r" (cr), [page] "+&r" (page), [pass] "+&r" (pass)
        : [rrc] "r" (&RRC_CR), [target] "r" (page_addr),
          [cmd] "r" (RRC_CR_WRITE_CMD), [normal] "r" (RRC_CR_NORMAL),
          [load] "r" (RRC_LOAD_BUFFER), [write] "r" (RRC_WRITE_BUFFER)
        : "memory");
}

/* Write one aligned page, the caller checks the address */
static int write_page_raw(uint32_t page_addr, const uint8_t *data)
{
    SEVS_ASSERT(RRAM_PAGE_SIZE == 32);
    SEVS_REQUIRE_NOT_NULL(data);

    /* Build the words from bytes, data may be unaligned */
    uint64_t words[4];
    for (int i = 0; i < 4; i++) {
        uint64_t w = 0;
        for (int b = 7; b >= 0; b--)
            w = (w << 8) | data[i * 8 + b];
        words[i] = w;
    }

    uint32_t irq_state = critical_enter();

#ifndef BAO_MMU_MACHINE_SIDE
    /* Lift the block. A sandbox build has its own page table for this. */
    __asm__ volatile ("csrc mstatus, %0" :: "r" (MSTATUS_MPRV) : "memory");
#endif

    /* Never read RRC_CR, a read can brick the board */

    /* Normal mode: write 4 x 64-bit words */
    RRC_CR = RRC_CR_NORMAL;
    memory_fence();

    volatile uint64_t *dst = (volatile uint64_t *)(uintptr_t)page_addr;
    for (int i = 0; i < 4; i++) {
        dst[i] = words[i];
        memory_fence();
    }

    /* Command mode, load, flush, back to normal */
    page_commands(page_addr);

    /* Flush data cache */
    cache_flush();

#ifndef BAO_MMU_MACHINE_SIDE
    /* The block goes back on, if it was on */
    __asm__ volatile ("csrs mstatus, %0" :: "r" (irq_state & MSTATUS_MPRV) : "memory");
#endif

    critical_exit(irq_state);

    /* The page may hold a key, so this copy of it goes */
    for (int i = 0; i < 4; i++)
        ((volatile uint64_t *)words)[i] = 0;

    return 0;
}

/* Read a page back and compare */
static int verify_page(uint32_t page_addr, const uint8_t *expected)
{
    SEVS_ASSERT(RRAM_PAGE_SIZE == 32);

    cache_flush();
    for (int i = 0; i < RRAM_PAGE_SIZE; i++) {
        uint8_t rb = *(volatile uint8_t *)(uintptr_t)(page_addr + i);
        if (rb != expected[i])
            return -1;
    }
    return 0;
}

/** @brief Write and verify a single 32-byte page with retry on failure.
 *  @param[in] page_addr Page-aligned address within the writable region.
 *  @param[in] data 32 bytes of data to write.
 *  @return 0 on success, -1 on bounds error, -2 on verify failure after retries.
 *  @req REQ-DABAO-RRAM-0002 */
int rram_write_page(uint32_t page_addr, const uint8_t *data)
{
    SEVS_ASSERT(RRAM_PAGE_SIZE == 32);
    SEVS_ASSERT(RRAM_USER_BASE < RRAM_USER_TOP);
    SEVS_REQUIRE_NOT_NULL(data);
    /* Bounds check, written so no sum can wrap. */
    if (page_addr < RRAM_WRITE_BASE || page_addr >= RRAM_USER_TOP)
        return -1;
    if (RRAM_USER_TOP - page_addr < RRAM_PAGE_SIZE)
        return -1;
    if (page_addr & (RRAM_PAGE_SIZE - 1))
        return -1;

    /* Write with retry and verification */
    for (int attempt = 0; attempt < RRAM_WRITE_RETRIES; attempt++) {
        write_page_raw(page_addr, data);
        if (verify_page(page_addr, data) == 0)
            return 0;
    }
    return -2;
}

/** @brief Erase a ReRAM page by writing 0xFF to all bytes.
 *  @param[in] page_addr Page-aligned address within the user ReRAM region.
 *  @return 0 on success, negative on error.
 *  @req REQ-DABAO-RRAM-0003 */
int rram_erase_page(uint32_t page_addr)
{
    SEVS_ASSERT(RRAM_PAGE_SIZE == 32);

    uint8_t ff[RRAM_PAGE_SIZE];
    for (int i = 0; i < RRAM_PAGE_SIZE; i++)
        ff[i] = 0xFF;
    return rram_write_page(page_addr, ff);
}

/** @brief Write an arbitrary byte range to ReRAM with read-modify-write for partial pages.
 *  @param[in] addr Starting byte address within the writable region.
 *  @param[in] data Source data buffer.
 *  @param[in] len Number of bytes to write.
 *  @return 0 on success, negative on error.
 *  @req REQ-DABAO-RRAM-0004 */
int rram_write(uint32_t addr, const uint8_t *data, uint32_t len)
{
    SEVS_ASSERT(RRAM_USER_BASE < RRAM_USER_TOP);
    SEVS_REQUIRE_NOT_NULL(data);
    if (addr < RRAM_WRITE_BASE || addr >= RRAM_USER_TOP)
        return -1;
    if (len > RRAM_USER_TOP - addr)
        return -1;
    if (len == 0)
        return 0;

    uint8_t page_buf[RRAM_PAGE_SIZE];

    /* Handle ragged start (unaligned beginning) */
    uint32_t offset_in_page = addr & (RRAM_PAGE_SIZE - 1);
    if (offset_in_page != 0) {
        uint32_t page_start = addr & ~(RRAM_PAGE_SIZE - 1);
        uint32_t copy_len = RRAM_PAGE_SIZE - offset_in_page;
        if (copy_len > len) copy_len = len;

        /* Read existing page */
        rram_read(page_start, page_buf, RRAM_PAGE_SIZE);

        /* Patch in new data */
        for (uint32_t i = 0; i < copy_len; i++)
            page_buf[offset_in_page + i] = data[i];

        int rc = rram_write_page(page_start, page_buf);
        if (rc != 0) return rc;

        data += copy_len;
        addr += copy_len;
        len -= copy_len;
    }

    /* Handle full aligned pages */
    for (int s_guard = 0; s_guard < 100000 && (len >= RRAM_PAGE_SIZE); s_guard++) {
        int rc = rram_write_page(addr, data);
        if (rc != 0) return rc;

        data += RRAM_PAGE_SIZE;
        addr += RRAM_PAGE_SIZE;
        len -= RRAM_PAGE_SIZE;
    }

    /* Handle ragged end */
    if (len > 0) {
        uint32_t page_start = addr;

        /* Read existing page */
        rram_read(page_start, page_buf, RRAM_PAGE_SIZE);

        /* Patch in new data */
        for (uint32_t i = 0; i < len; i++)
            page_buf[i] = data[i];

        int rc = rram_write_page(page_start, page_buf);
        if (rc != 0) return rc;
    }

    return 0;
}