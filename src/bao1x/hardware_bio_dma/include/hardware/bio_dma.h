/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Memory copies on BIO core 3
 * Takes core 3 and DMA windows 0 to 2.
 */

#ifndef _HARDWARE_BIO_DMA_H
#define _HARDWARE_BIO_DMA_H

#include "bao/platform.h"

/* In the sandbox the window starts above the machine data and page tables */
#ifdef BAO_MMU
#define BIO_DMA_SRAM_BASE   0x6101C000u
#define BIO_DMA_SRAM_SIZE   0x1E4000u
#else
#define BIO_DMA_SRAM_BASE   0x61000000u
#define BIO_DMA_SRAM_SIZE   0x200000u
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Load the DMA program and start core 3, call it once */
void bio_dma_init(void);

/* Copy and wait. Word aligned, len a multiple of 4, otherwise -1. */
int bio_dma_memcpy(void *dst, const void *src, uint32_t len);

/*
 * Start a copy and return. Word aligned, len a multiple of 4, otherwise -1.
 * Check it with bio_dma_busy() or bio_dma_wait().
 */
int bio_dma_start(void *dst, const void *src, uint32_t len);

/* True while a copy is running */
bool bio_dma_busy(void);

/* Wait for the copy, then flush the data cache */
void bio_dma_wait(void);

#ifdef __cplusplus
}
#endif

#endif
