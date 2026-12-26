/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * SHAKE streams on the four BIO cores
 *
 * A job is a Keccak state, a block count and a rate.
 * Jobs queue on a core through its FIFO. Word 53 is set when one is done.
 * rovari_bio_setup calls bio_init at 700 MHz, once at startup.
 * 0x500F flushes the data cache around the DMA buffers.
 */

#ifndef ROVARI_BIO_XOF_LANES_H
#define ROVARI_BIO_XOF_LANES_H

#include "hardware/bio.h"
#include "bio_xof.h"

#define ROVARI_BIO_CORES      4u
/* Job slots per core, up to 8 */
#ifndef ROVARI_BIO_SLOTS
#define ROVARI_BIO_SLOTS      3u
#endif
#define ROVARI_XOF_JOB_WORDS  56u
#define ROVARI_XOF_OUT_WORDS  (5u * 42u)
#define ROVARI_XOF_DONE_WORD  53u

/* A core takes an entry only while this many are left */
#define ROVARI_XOF_MIN_LEFT   3u

/* Polls before a core is given up on */
#if defined(ROVARI_XOF_TEST_NO_START)
#define ROVARI_XOF_PATIENCE   2000u
#else
#define ROVARI_XOF_PATIENCE   4000000u
#endif

#define ROVARI_SLOT_FREE      0u
#define ROVARI_SLOT_RUNNING   1u

static uint32_t rovari_xof_job[ROVARI_BIO_CORES][ROVARI_BIO_SLOTS][ROVARI_XOF_JOB_WORDS]
    __attribute__((aligned(64)));
static uint32_t rovari_xof_out[ROVARI_BIO_CORES][ROVARI_BIO_SLOTS][ROVARI_XOF_OUT_WORDS]
    __attribute__((aligned(64)));

static uint8_t rovari_slot_state[ROVARI_BIO_CORES][ROVARI_BIO_SLOTS];
static uint8_t rovari_slot_entry[ROVARI_BIO_CORES][ROVARI_BIO_SLOTS];

static int rovari_bio_ready;
static uint32_t rovari_xof_running;
static int rovari_xof_scan;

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

/* Zeros that the compiler may not leave out. */
static void rovari_xof_wipe(void *p, size_t n)
{
  memset(p, 0, n);
  __asm__ volatile ("" : : "r"(p) : "memory");
}

/* Starts the four cores on the squeeze program. Returns 0 on success. */
__attribute__((unused))
static int rovari_bio_setup(void)
{
  if (bio_init(700000000u) != 0)
  {
    return -1;
  }

  for (uint32_t c = 0; c < ROVARI_BIO_CORES; c++)
  {
    if (bio_load_code_words(c, rovari_bio_xof, ROVARI_BIO_XOF_WORDS) != 0)
    {
      return -1;
    }
  }

  if (bio_allow_range(0, (uint32_t)(uintptr_t)rovari_xof_job,
                      sizeof(rovari_xof_job)) != 0 ||
      bio_allow_range(1, (uint32_t)(uintptr_t)rovari_xof_out,
                      sizeof(rovari_xof_out)) != 0)
  {
    return -1;
  }

  BIO_SFR_EVENT_CLR = 0xFu;

  /* Test only. Cores never start, so every job falls back to the CPU. */
#if !defined(ROVARI_XOF_TEST_NO_START)
  bio_start_cores(0xFu);
#endif

  memset(rovari_slot_state, 0, sizeof(rovari_slot_state));
  rovari_xof_running = 0;
  rovari_bio_ready = 1;
  return 0;
}

/* The slots of core c that are running, as a count. */
static uint32_t rovari_xof_core_load(uint32_t c)
{
  uint32_t n = 0;

  for (uint32_t s = 0; s < ROVARI_BIO_SLOTS; s++)
  {
    n += rovari_slot_state[c][s] == ROVARI_SLOT_RUNNING;
  }

  return n;
}

/* Queue a state on core c. Returns the slot, or -1 if none is free. */
static int rovari_xof_start(uint32_t c, const uint64_t *state, uint32_t blocks,
                            uint32_t rate_words, uint32_t entry)
{
  for (uint32_t s = 0; s < ROVARI_BIO_SLOTS; s++)
  {
    if (rovari_slot_state[c][s] == ROVARI_SLOT_FREE)
    {
      uint32_t *job = rovari_xof_job[c][s];

      /* A write to a full FIFO is dropped, so the core is left alone. */
      if (bio_fifo_full(c))
      {
        return -1;
      }

      memcpy(job, state, 25 * sizeof(uint64_t));
      job[50] = blocks;
      job[51] = rate_words;
      job[52] = (uint32_t)(uintptr_t)rovari_xof_out[c][s];
      job[ROVARI_XOF_DONE_WORD] = 0;

      rovari_bio_flush();
      bio_fifo_push(c, (uint32_t)(uintptr_t)job);

      rovari_slot_state[c][s] = ROVARI_SLOT_RUNNING;
      rovari_slot_entry[c][s] = (uint8_t)entry;
      rovari_xof_running++;
      return (int)s;
    }
  }

  return -1;
}

/* Find a finished job. Returns 1 with its core and slot, or 0. */
static int rovari_xof_next_done(uint32_t *core, uint32_t *slot)
{
  if (rovari_xof_running == 0)
  {
    return 0;
  }

  if ((BIO_SFR_EVENT_STATUS & 0xFu) != 0)
  {
    BIO_SFR_EVENT_CLR = 0xFu;
    rovari_bio_flush();
    rovari_xof_scan = 1;
  }

  if (!rovari_xof_scan)
  {
    return 0;
  }

  for (uint32_t c = 0; c < ROVARI_BIO_CORES; c++)
  {
    for (uint32_t s = 0; s < ROVARI_BIO_SLOTS; s++)
    {
      if (rovari_slot_state[c][s] == ROVARI_SLOT_RUNNING &&
          rovari_xof_job[c][s][ROVARI_XOF_DONE_WORD] != 0)
      {
        *core = c;
        *slot = s;
        return 1;
      }
    }
  }

  rovari_xof_scan = 0;
  return 0;
}

/* Clears a slot's buffers and frees it. The job must be done or given up. */
static void rovari_xof_release(uint32_t c, uint32_t s)
{
  rovari_xof_wipe(rovari_xof_job[c][s], sizeof(rovari_xof_job[c][s]));
  rovari_xof_wipe(rovari_xof_out[c][s], sizeof(rovari_xof_out[c][s]));

  if (rovari_slot_state[c][s] == ROVARI_SLOT_RUNNING)
  {
    rovari_xof_running--;
  }

  rovari_slot_state[c][s] = ROVARI_SLOT_FREE;
}

static inline const uint8_t *rovari_xof_bytes(uint32_t c, uint32_t s)
{
  return (const uint8_t *)rovari_xof_out[c][s];
}

static inline const uint32_t *rovari_xof_state(uint32_t c, uint32_t s)
{
  return rovari_xof_job[c][s];
}

#endif
