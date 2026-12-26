/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * I2S output from the BIO for an audio DAC
 */

#include "hardware/bio_i2s.h"
#include "hardware/bio.h"
#include "bao/platform.h"
#include "sevs_runtime.h"

#define I2S_MASK        (1u << BIO_I2S_CORE)
#define FEED_MASK       (1u << BIO_I2S_FEED_CORE)

#define RING_BYTES      (BIO_I2S_RING_FRAMES * 8u)
#define RING_MASK       (RING_BYTES - 1u)

SEVS_STATIC_ASSERT((BIO_I2S_RING_FRAMES & (BIO_I2S_RING_FRAMES - 1u)) == 0u,
                   "BIO_I2S_RING_FRAMES must be a power of two");
SEVS_STATIC_ASSERT(BIO_I2S_CORE == 1 && BIO_I2S_FEED_CORE == 2,
                   "the BIO programs read FIFO 1 as x17 and FIFO 2 as x18");

/*
 * I2S core, core 1
 *
 * FIFO 1 gives it the underrun count address, the DIN, WS and BCLK masks,
 * then left and right words. A quantum is half a BCLK period.
 * It sends zeros and counts an underrun when FIFO 1 runs low.
 * Bits 19:15 and 24:20 must not be 20 outside the waits, the core reads
 * that as a quantum wait.
 */
static const uint32_t bio_i2s_code[] = {
    0x00088413,  /* 000: addi x8,x17,0       status address */
    0x00088193,  /* 004: addi x3,x17,0       DIN mask */
    0x00088213,  /* 008: addi x4,x17,0       WS mask */
    0x00088393,  /* 00C: addi x7,x17,0       BCLK mask */
    0x0041E733,  /* 010: or x14,x3,x4 */
    0x00776733,  /* 014: or x14,x14,x7 */
    0x00070D13,  /* 018: addi x26,x14,0      GPIO mask */
    0x00020A93,  /* 01C: addi x21,x4,0       idle: WS high */
    0x00070C13,  /* 020: addi x24,x14,0      outputs */
    0x00000493,  /* 024: addi x9,x0,0        underruns */
    0x00000693,  /* 028: addi x13,x0,0       carried bit */
    0x00088513,  /* 02C: addi x10,x17,0      first left */
    0x00088593,  /* 030: addi x11,x17,0      first right */
    0x007267B3,  /* 034: or x15,x4,x7 */
    0x00000A13,  /* 038: addi x20,x0,0       wait */
    0x00078A93,  /* 03C: addi x21,x15,0      BCLK high, WS high */
    0x00155613,  /* 040: srli x12,x10,0x1    frame: */
    0x00D66633,  /* 044: or x12,x12,x13 */
    0x01F51693,  /* 048: slli x13,x10,0x1f */
    0x00000313,  /* 04C: addi x6,x0,0        WS low: left */
    0x084000EF,  /* 050: jal x1,d4 <shift31> */
    0x41F65793,  /* 054: srai x15,x12,0x1f   last left bit */
    0x0037F7B3,  /* 058: and x15,x15,x3 */
    0x0067E7B3,  /* 05C: or x15,x15,x6 */
    0x00000A13,  /* 060: addi x20,x0,0       wait */
    0x00078A93,  /* 064: addi x21,x15,0      BCLK low */
    0x0077E7B3,  /* 068: or x15,x15,x7 */
    0x0015D613,  /* 06C: srli x12,x11,0x1    right word */
    0x00D66633,  /* 070: or x12,x12,x13 */
    0x01F59693,  /* 074: slli x13,x11,0x1f */
    0x00020313,  /* 078: addi x6,x4,0        WS high: right */
    0x00942023,  /* 07C: sw x9,0(x8)         underrun count, every frame */
    0x00000A13,  /* 080: addi x20,x0,0       wait */
    0x00078A93,  /* 084: addi x21,x15,0      BCLK high */
    0x04C000EF,  /* 088: jal x1,d4 <shift31> */
    0x41F65793,  /* 08C: srai x15,x12,0x1f   last right bit */
    0x0037F7B3,  /* 090: and x15,x15,x3 */
    0x0067E7B3,  /* 094: or x15,x15,x6 */
    0x00000A13,  /* 098: addi x20,x0,0       wait */
    0x00078A93,  /* 09C: addi x21,x15,0      BCLK low */
    0x0077E7B3,  /* 0A0: or x15,x15,x7 */
    0x01AF5713,  /* 0A4: srli x14,x30,0x1a   FIFO 1 level > 1 */
    0x00177713,  /* 0A8: andi x14,x14,1 */
    0x00071A63,  /* 0AC: bne x14,x0,c0 <have> */
    0x00000513,  /* 0B0: addi x10,x0,0       underrun: zeros */
    0x00000593,  /* 0B4: addi x11,x0,0 */
    0x00148493,  /* 0B8: addi x9,x9,1 */
    0x00C0006F,  /* 0BC: jal x0,c8 <next> */
    0x00088513,  /* 0C0: addi x10,x17,0      have: next left */
    0x00088593,  /* 0C4: addi x11,x17,0      next right */
    0x00000A13,  /* 0C8: addi x20,x0,0       next: wait */
    0x00078A93,  /* 0CC: addi x21,x15,0      BCLK high */
    0xF71FF06F,  /* 0D0: jal x0,40 <frame> */
    0x01F00293,  /* 0D4: addi x5,x0,31       shift31: */
    0x41F65793,  /* 0D8: srai x15,x12,0x1f   bit: */
    0x0037F7B3,  /* 0DC: and x15,x15,x3 */
    0x0067E7B3,  /* 0E0: or x15,x15,x6 */
    0x00000A13,  /* 0E4: addi x20,x0,0       wait */
    0x00078A93,  /* 0E8: addi x21,x15,0      BCLK low */
    0x0077E7B3,  /* 0EC: or x15,x15,x7 */
    0x00161613,  /* 0F0: slli x12,x12,0x1 */
    0xFFF28293,  /* 0F4: addi x5,x5,-1 */
    0x00000A13,  /* 0F8: addi x20,x0,0       wait */
    0x00078A93,  /* 0FC: addi x21,x15,0      BCLK high */
    0xFC029CE3,  /* 100: bne x5,x0,d8 <bit> */
    0x00008067,  /* 104: jalr x0,0(x1) */
};

/* Feeder core, core 2, copies the ring buffer into FIFO 1 */
static const uint32_t bio_i2s_feed_code[] = {
    0x00090413,  /* 000: addi x8,x18,0       ring */
    0x00090493,  /* 004: addi x9,x18,0       size less one */
    0x00090513,  /* 008: addi x10,x18,0      control block */
    0x00000593,  /* 00C: addi x11,x0,0       read offset */
    0x00052603,  /* 010: lw x12,0(x10)       poll: write offset */
    0x00B61663,  /* 014: bne x12,x11,20 <copy> */
    0x00000A13,  /* 018: addi x20,x0,0       wait */
    0xFF5FF06F,  /* 01C: jal x0,10 <poll> */
    0x00B406B3,  /* 020: add x13,x8,x11      copy: */
    0x0006A703,  /* 024: lw x14,0(x13) */
    0x00070893,  /* 028: addi x17,x14,0      push into FIFO 1 */
    0x00458593,  /* 02C: addi x11,x11,4 */
    0x0095F5B3,  /* 030: and x11,x11,x9 */
    0x00B52223,  /* 034: sw x11,4(x10)       read offset for the CPU */
    0xFD9FF06F,  /* 038: jal x0,10 <poll> */
};

/* Shared with the cores through DMA window 3, so page aligned */
typedef struct {
    volatile uint32_t wr;           /* 0x00: CPU's write offset, bytes */
    volatile uint32_t rd;           /* 0x04: feeder's read offset, bytes */
    volatile uint32_t underruns;    /* 0x08: stored by the I2S core */
    uint32_t reserved[5];
    volatile uint32_t ring[BIO_I2S_RING_FRAMES * 2u];
} bio_i2s_block_t;

static bio_i2s_block_t s_blk __attribute__((aligned(4096)));

static uint32_t s_div = 0;          /* quantum divider, 0 before init */
static uint32_t s_rate = 0;
static uint32_t s_wr = 0;           /* CPU's copy of s_blk.wr */
static uint32_t s_room = 0;         /* frames known to fit */
static uint32_t s_snap_saved = 0;   /* SFR_CONFIG bits 2:0 before start */
static int s_running = 0;

/* SFR_CONFIG bits 2:0: snap output enable and which core (bio_bdma.sv 504) */
#define CONFIG_SNAP_OUT_BITS    0x7u

/* Flush the data cache, it does not see BIO stores */
static void dcache_flush(void)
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

/* the underrun count is left alone: it stays readable after a stop */
static void ring_reset(void)
{
    s_blk.wr = 0;
    s_blk.rd = 0;
    s_wr = 0;
    s_room = 0;
    memory_fence();
}

/** @brief Load the I2S and feeder programs and set the frame rate.
 *  @param[in] sample_rate Frames per second.
 *  @return 0 on success, -1 if the rate cannot be made or a load failed.
 *  @req REQ-DABAO-BIO-I2S-0001 */
int bio_i2s_init(uint32_t sample_rate)
{
    uint32_t fclk = bio_get_fclk();
    uint32_t div;

    SEVS_ASSERT(fclk > 0);
    if (fclk == 0 || sample_rate == 0 || sample_rate > 200000u)
        return -1;

    /* half a BCLK period in FCLK cycles, rounded: fclk / (128 rate) */
    div = (fclk + 64u * sample_rate) / (128u * sample_rate);
    if (div < BIO_I2S_MIN_DIV || div > 65535u)
        return -1;

    if (s_running)
        bio_i2s_stop();
    /* parks both cores, so the loads below are safe */
    bio_stop_cores(I2S_MASK | FEED_MASK);

    if (bio_load_code_words(BIO_I2S_CORE, bio_i2s_code,
                            sizeof(bio_i2s_code) / sizeof(bio_i2s_code[0])) != 0)
        return -1;
    if (bio_load_code_words(BIO_I2S_FEED_CORE, bio_i2s_feed_code,
                            sizeof(bio_i2s_feed_code) / sizeof(bio_i2s_feed_code[0])) != 0)
        return -1;

    bio_set_divider(BIO_I2S_CORE, (uint16_t)div, 0);
    bio_set_divider(BIO_I2S_FEED_CORE, (uint16_t)BIO_I2S_FEED_DIV, 0);

    ring_reset();
    s_blk.underruns = 0;
    if (bio_allow_range(BIO_I2S_WINDOW, (uint32_t)(uintptr_t)&s_blk, sizeof(s_blk)) != 0)
        return -1;

    /* Event slot 2, x30 bit 26 reads 1 while FIFO 1 holds two words or more */
    BIO_SFR_ELEVEL = (BIO_SFR_ELEVEL & ~(0xFu << 8)) | (1u << 8);
    BIO_SFR_ETYPE = (BIO_SFR_ETYPE & ~((1u << 2) | (1u << 10))) | (1u << 18);

    s_div = div;
    s_rate = (fclk + 64u * div) / (128u * div);
    return 0;
}

/** @brief The quantum divider in use (half a BCLK period in FCLK cycles).
 *  @req REQ-DABAO-BIO-I2S-0002 */
uint32_t bio_i2s_divider(void)
{
    return s_div;
}

/** @brief The frame rate the divider gives, in Hz.
 *  @req REQ-DABAO-BIO-I2S-0002 */
uint32_t bio_i2s_rate(void)
{
    return s_rate;
}

/** @brief Start both cores and hand them their parameters.
 *  @req REQ-DABAO-BIO-I2S-0003 */
void bio_i2s_start(void)
{
    uint32_t cfg;

    SEVS_ASSERT(s_div != 0);
    if (s_div == 0 || s_running)
        return;

    bio_map_pin(BIO_I2S_PIN_DIN);
    bio_map_pin(BIO_I2S_PIN_WS);
    bio_map_pin(BIO_I2S_PIN_BCLK);

    /* snap every BIO pad change to the I2S core's quantum */
    cfg = BIO_SFR_CONFIG;
    s_snap_saved = cfg & CONFIG_SNAP_OUT_BITS;
    BIO_SFR_CONFIG = (cfg & ~CONFIG_SNAP_OUT_BITS) | BIO_CONFIG_SNAP_OUT_EN
                   | BIO_CONFIG_SNAP_OUT_WHICH(BIO_I2S_CORE);

    s_blk.underruns = 0;
    memory_fence();

    /* Start both cores, their FIFOs are now empty */
    bio_start_cores(I2S_MASK | FEED_MASK);

    /* Parameters go in before the feeder can add frames */
    BIO_SFR_TXF1 = (uint32_t)(uintptr_t)&s_blk.underruns;
    BIO_SFR_TXF1 = 1u << BIO_I2S_PIN_DIN;
    BIO_SFR_TXF1 = 1u << BIO_I2S_PIN_WS;
    BIO_SFR_TXF1 = 1u << BIO_I2S_PIN_BCLK;
    BIO_SFR_TXF2 = (uint32_t)(uintptr_t)&s_blk.ring[0];
    BIO_SFR_TXF2 = RING_MASK;
    BIO_SFR_TXF2 = (uint32_t)(uintptr_t)&s_blk;
    memory_fence();
    s_running = 1;
}

/** @brief Stop both cores, restore snap output and free the pins.
 *  @req REQ-DABAO-BIO-I2S-0004 */
void bio_i2s_stop(void)
{
    if (!s_running)
        return;
    bio_stop_cores(I2S_MASK | FEED_MASK);
    BIO_SFR_CONFIG = (BIO_SFR_CONFIG & ~CONFIG_SNAP_OUT_BITS) | s_snap_saved;
    bio_unmap_pin(BIO_I2S_PIN_DIN);
    bio_unmap_pin(BIO_I2S_PIN_WS);
    bio_unmap_pin(BIO_I2S_PIN_BCLK);
    ring_reset();
    s_running = 0;
}

/* bytes waiting in the ring, from the feeder's last stored offset */
static uint32_t ring_used(void)
{
    dcache_flush();
    return (s_wr - s_blk.rd) & RING_MASK;
}

/** @brief Frames that can be queued now.
 *  @req REQ-DABAO-BIO-I2S-0005 */
uint32_t bio_i2s_space(void)
{
    s_room = (RING_BYTES - 8u - ring_used()) / 8u;
    return s_room;
}

/** @brief Frames queued that the feeder core has not taken yet.
 *  @req REQ-DABAO-BIO-I2S-0005 */
uint32_t bio_i2s_pending(void)
{
    return ring_used() / 8u;
}

/* one frame into the ring; the caller has checked the room */
static void put_frame(uint32_t left, uint32_t right)
{
    uint32_t i = s_wr / 4u;
    s_blk.ring[i] = left;
    s_blk.ring[i + 1u] = right;
    s_wr = (s_wr + 8u) & RING_MASK;
    s_room--;
}

/* the frames are in SRAM before the feeder can see the new offset */
static void publish(void)
{
    memory_fence();
    s_blk.wr = s_wr;
    memory_fence();
}

static int have_room(void)
{
    if (s_room == 0)
        (void)bio_i2s_space();
    return s_room != 0;
}

/** @brief Queue 16 bit stereo frames.
 *  @param[in] lr Left and right samples per frame.
 *  @param[in] frames Number of frames.
 *  @return Frames queued.
 *  @req REQ-DABAO-BIO-I2S-0006 */
uint32_t bio_i2s_queue16(const int16_t *lr, uint32_t frames)
{
    uint32_t n = 0;
    SEVS_REQUIRE_NOT_NULL(lr);
    while (n < frames && have_room()) {
        put_frame((uint32_t)(uint16_t)lr[2u * n] << 16,
                  (uint32_t)(uint16_t)lr[2u * n + 1u] << 16);
        n++;
    }
    publish();
    return n;
}

/** @brief Queue 24 bit stereo frames (low 24 bits of each int32_t).
 *  @param[in] lr Left and right samples per frame.
 *  @param[in] frames Number of frames.
 *  @return Frames queued.
 *  @req REQ-DABAO-BIO-I2S-0006 */
uint32_t bio_i2s_queue24(const int32_t *lr, uint32_t frames)
{
    uint32_t n = 0;
    SEVS_REQUIRE_NOT_NULL(lr);
    while (n < frames && have_room()) {
        put_frame(((uint32_t)lr[2u * n] & 0xFFFFFFu) << 8,
                  ((uint32_t)lr[2u * n + 1u] & 0xFFFFFFu) << 8);
        n++;
    }
    publish();
    return n;
}

/** @brief Queue raw 32 bit slot words.
 *  @param[in] lr Left and right words per frame.
 *  @param[in] frames Number of frames.
 *  @return Frames queued.
 *  @req REQ-DABAO-BIO-I2S-0006 */
uint32_t bio_i2s_queue32(const uint32_t *lr, uint32_t frames)
{
    uint32_t n = 0;
    SEVS_REQUIRE_NOT_NULL(lr);
    while (n < frames && have_room()) {
        put_frame(lr[2u * n], lr[2u * n + 1u]);
        n++;
    }
    publish();
    return n;
}

/** @brief Frames sent as zeros since bio_i2s_start (still readable after
 *  bio_i2s_stop, until the next start or init).
 *  @req REQ-DABAO-BIO-I2S-0007 */
uint32_t bio_i2s_underruns(void)
{
    dcache_flush();
    return s_blk.underruns;
}
