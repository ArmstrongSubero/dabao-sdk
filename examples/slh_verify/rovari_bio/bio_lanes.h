/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * WOTS+ chains on the four BIO cores
 *
 * A core takes a 32 word job from SRAM and sets its event bit when done.
 * rovari_bio_setup calls bio_init at 700 MHz, once at startup.
 * 0x500F flushes the data cache around the jobs.
 */

#ifndef ROVARI_BIO_LANES_H
#define ROVARI_BIO_LANES_H

#include "hardware/bio.h"
#include "bio_wots.h"

#define ROVARI_BIO_CORES  4u
#define ROVARI_BIO_RATIO  4u

static uint32_t rovari_bio_jobs[ROVARI_BIO_CORES][32] __attribute__((aligned(64)));
static int rovari_bio_ready;

static inline void rovari_bio_flush(void)
{
  __asm__ volatile (
    "fence\n"
    ".word 0x500F\n"
    "nop\n"
    "nop\n"
    "nop\n"
    "nop\n"
    ::: "memory"
  );
}

static inline uint32_t rovari_bswap(uint32_t x)
{
  return (x << 24) | ((x & 0xFF00u) << 8) | ((x >> 8) & 0xFF00u) | (x >> 24);
}

/* Starts the four cores on the chain program. Returns 0 on success. */
static int rovari_bio_setup(void)
{
  if (bio_init(700000000u) != 0)
  {
    return -1;
  }

  for (uint32_t c = 0; c < ROVARI_BIO_CORES; c++)
  {
    if (bio_load_code_words(c, rovari_bio_wots, ROVARI_BIO_WOTS_WORDS) != 0)
    {
      return -1;
    }
  }

  if (bio_allow_range(0, (uint32_t)(uintptr_t)rovari_bio_jobs,
                      sizeof(rovari_bio_jobs)) != 0)
  {
    return -1;
  }

  BIO_SFR_EVENT_CLR = 0xFu;
  bio_start_cores(0xFu);
  rovari_bio_ready = 1;
  return 0;
}

#endif
