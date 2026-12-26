/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * WOTS+ key generation on the CPU and the SCE together
 *
 * Two SCE lanes and one CPU lane take chains in turn.
 * A failed engine falls back to the CPU.
 * Needs the single file build, it calls static functions in slh_sha2.c.
 */

#ifndef ROVARI_SLH_WOTS_LANES_H
#define ROVARI_SLH_WOTS_LANES_H

#include "sha256_rv32.h"
#include "sce_sha256.h"

typedef struct {
  uint32_t v[24];    /* state words, then the block, as in sha2_256_t */
  uint32_t w[24];    /* the CPU parts' working words */
  uint32_t k;        /* chain */
  uint32_t step;     /* compression running, 0 is the PRF */
  uint32_t part;     /* CPU part to run next */
  uint32_t slot;     /* SCE lanes, first word of its MSG slot */
  int active;        /* has a chain */
  int fresh;         /* the whole block is new, not only the chain value */
  int ready;         /* SCE lanes, the block is set up for the next start */
} rovari_lane_t;

typedef struct {
  slh_var_t *var;
  uint8_t   *out;
  uint32_t   w1;
  uint32_t   words;
  uint32_t   next;
  uint32_t   len;
  uint32_t   prf[16];
  uint32_t   f0[16];
} rovari_wots_job_t;

/* Builds the block for x with the library, from the ADRS in var. */
static void rovari_lane_block(slh_var_t *var, uint32_t *v, const uint8_t *x)
{
  sha2_256_t sha2;

  sha2_256_copy(&sha2, &var->sha2_256_pk_seed);
  sha2_256_adrsc(&sha2, var);
  sha2_256_update(&sha2, x, var->prm->n);
  sha2_256_final_pad(&sha2);
  memcpy(v, sha2.s, sizeof(sha2.s));
  slh_zeroize(&sha2, sizeof(sha2));
}

/* The chain value starts two bytes into word 5, so words are split */
static void rovari_lane_patch(uint32_t *m, const uint32_t *o, uint32_t words,
                              uint32_t step)
{
  uint32_t i;

  m[5] = ((step & 0xFFu) << 8) | ((step >> 8) & 0xFFu) | (o[0] << 16);
  for (i = 1; i < words; i++)
  {
    m[5 + i] = (o[i - 1] >> 16) | (o[i] << 16);
  }
  m[5 + words] = (o[words - 1] >> 16) | (m[5 + words] & 0xFFFF0000u);
}

/* Copy a template block and set its chain address */
static void rovari_lane_template(uint32_t *m, const uint32_t *t, uint32_t k)
{
  uint8_t *mp = (uint8_t *)m;

  for (uint32_t i = 0; i < 16; i++)
  {
    m[i] = t[i];
  }
  mp[14] = (uint8_t)(k >> 24);
  mp[15] = (uint8_t)(k >> 16);
  mp[16] = (uint8_t)(k >> 8);
  mp[17] = (uint8_t)k;
}

static void rovari_lane_state(const rovari_wots_job_t *j, rovari_lane_t *l)
{
  for (uint32_t i = 0; i < 8; i++)
  {
    l->v[i] = j->var->sha2_256_pk_seed.s[i];
  }
}

/* Gives a lane the next chain, if any is left. */
static void rovari_lane_begin(rovari_wots_job_t *j, rovari_lane_t *l)
{
  if (j->next >= j->len)
  {
    l->active = 0;
    return;
  }

  l->k = j->next++;
  rovari_lane_state(j, l);
  rovari_lane_template(&l->v[8], j->prf, l->k);
  l->step = 0;
  l->part = 0;
  l->active = 1;
  l->fresh = 1;
  l->ready = 1;
}

/* Finish a chain and start the next one, or set up the next block */
static void rovari_lane_next(rovari_wots_job_t *j, rovari_lane_t *l, int cpu)
{
  if (l->step == j->w1)
  {
    memcpy(j->out + l->k * j->var->prm->n, l->v, j->var->prm->n);
    rovari_lane_begin(j, l);
    return;
  }

  if (l->step == 0)
  {
    rovari_lane_template(&l->v[8], j->f0, l->k);
    l->fresh = 1;
  }
  rovari_lane_patch(&l->v[8], l->v, j->words, l->step);
  if (cpu)
  {
    rovari_lane_state(j, l);
  }

  l->step++;
  l->ready = 1;
}

static void rovari_lane_cpu_part(rovari_lane_t *l)
{
  switch (l->part)
  {
    case 0:
      rovari_sha256_rv32_part0(l->v, l->w);
      break;
    case 1:
      rovari_sha256_rv32_part1(l->w);
      break;
    case 2:
      rovari_sha256_rv32_part2(l->w);
      break;
    default:
      rovari_sha256_rv32_part3(l->v, l->w);
      break;
  }
  l->part = (l->part + 1) & 3;
}

/* Start a block on an SCE lane, all of it or just the changed words */
static void rovari_lane_start(rovari_lane_t *l, uint32_t words)
{
  HASH_SEGPTR(4) = l->slot;
  if (l->fresh)
  {
    rovari_sce_sha256_start_iv(&l->v[8], l->slot, 0, 16);
    l->fresh = 0;
  }
  else
  {
    rovari_sce_sha256_start_iv(&l->v[8], l->slot, 5, words + 1);
  }
  l->ready = 0;
}

/* Makes the len chain ends of one WOTS+ key in out, w1 = w - 1. */
static void rovari_wots_pkgen(slh_var_t *var, uint8_t *out, uint32_t len,
                              uint32_t w1)
{
  rovari_wots_job_t j;
  rovari_lane_t s[2];
  rovari_lane_t cl;
  uint32_t cur = 0;

  if (rovari_sce_sha256_set_iv(var->sha2_256_pk_seed.s) != 0)
  {
    uint8_t *sk = out;

    for (uint32_t k = 0; k < len; k++)
    {
      adrs_set_chain_address(var, k);
      var->prm->wots_chain(var, sk, w1);
      sk += var->prm->n;
    }
    return;
  }

  j.var = var;
  j.out = out;
  j.w1 = w1;
  j.words = var->prm->n / 4;
  j.next = 0;
  j.len = len;

  /* the two templates, for chain 0, from the library */
  adrs_set_chain_address(var, 0);
  adrs_set_type(var, ADRS_WOTS_PRF);
  adrs_set_tree_index(var, 0);
  rovari_lane_block(var, s[0].v, var->sk_seed);
  memcpy(j.prf, &s[0].v[8], sizeof(j.prf));

  memset(s[1].v, 0, sizeof(s[1].v));
  adrs_set_type(var, ADRS_WOTS_HASH);
  adrs_set_tree_index(var, 0);
  adrs_set_hash_address(var, 0);
  rovari_lane_block(var, s[0].v, (const uint8_t *)s[1].v);
  memcpy(j.f0, &s[0].v[8], sizeof(j.f0));

  s[0].slot = 0;
  s[1].slot = 16;
  rovari_lane_begin(&j, &s[0]);
  rovari_lane_begin(&j, &s[1]);
  rovari_lane_begin(&j, &cl);

  while (s[0].active || s[1].active || cl.active)
  {
    rovari_lane_t *a = &s[cur];
    rovari_lane_t *b = &s[cur ^ 1];
    int started = 0;

    /* with no chains left a free SCE lane takes over the CPU's chain */
    if (j.next >= j.len && cl.active && cl.part == 0)
    {
      rovari_lane_t *f = !a->active ? a : !b->active ? b : NULL;

      if (f != NULL)
      {
        uint32_t slot = f->slot;

        *f = cl;
        f->slot = slot;
        f->fresh = 1;
        f->ready = 1;
        cl.active = 0;
      }
    }

    if (a->active && a->ready)
    {
      rovari_lane_start(a, j.words);
      started = 1;
    }

    /* while the engine runs, the other SCE lane's next block */
    if (b->active && !b->ready)
    {
      rovari_lane_next(&j, b, 0);
    }

    if (cl.active)
    {
      rovari_lane_cpu_part(&cl);
      if (cl.part == 0)
      {
        rovari_lane_next(&j, &cl, 1);
      }
    }

    if (started)
    {
      if (rovari_sce_sha256_finish_iv(a->v, j.words) != 0)
      {
        rovari_lane_state(&j, a);
        rovari_sha256_compress_rv32(a->v);
        a->fresh = 1;
      }
    }
    else if (a->active && !a->ready)
    {
      rovari_lane_next(&j, a, 0);
    }

    cur ^= 1;
  }

  slh_zeroize(&j, sizeof(j));
  slh_zeroize(s, sizeof(s));
  slh_zeroize(&cl, sizeof(cl));
}

#endif
