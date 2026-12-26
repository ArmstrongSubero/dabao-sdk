/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Run time check for BAO_READ32 and BAO_WRITE32
 * Refuses the access and prints a line. Weak, so a project can replace it.
 */

#include <stdint.h>
#define BAO_DRIVER
#include "bao/bao_forbidden.h"
#include "bao/stdlib.h"
#include "bao_reset.h"

/** @brief Refuse an access to a forbidden address.
 *  @param[in] addr     The address that was asked for.
 *  @param[in] is_write 1 for a write, 0 for a read.
 *  @return Nonzero, which tells the caller not to perform the access.
 *  @req REQ-DABAO-FORBID-0001 */
__attribute__((weak)) int bao_guard_violation(uint32_t addr, int is_write)
{
    mini_printf("blocked %s at 0x%08x\r\n", is_write ? "write" : "read",
                (unsigned)addr);
    return 1;
}

#ifndef BAO_MMU
/** @brief Read a word of the chip's public serial number or UUID.
 *  @param[in] word 0 to 7 for the serial number, 8 to 15 for the UUID.
 *  @return The word, or 0 for any other index.
 *  @req REQ-DABAO-FORBID-0002 */
uint32_t bao_public_slot(uint32_t word)
{
    if (word >= 16u) {
        return 0;
    }
    return bao_open_read32(0x603E0000UL + 4u * word);
}

/** @brief Reset the chip. It boots again from boot0. Does not return.
 *  @req REQ-DABAO-FORBID-0003 */
void bao_software_reset(void)
{
    (void)critical_enter();
    BAO_DRIVER_WRITE32(0x40040080UL, 0x000055AAu);

    while (1) { }
}
#endif
