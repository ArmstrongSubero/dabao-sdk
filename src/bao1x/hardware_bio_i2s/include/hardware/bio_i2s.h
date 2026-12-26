/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * I2S output from the BIO for an audio DAC
 *
 *   BCLK  BIO5  PB5  header pin 35
 *   WS    BIO4  PB4  header pin 34
 *   DIN   BIO3  PB3  header pin 32
 *
 * Stereo, 64 BCLK per frame, MSB first, WS low for left.
 * WS is fclk / 128N, so 48 kHz comes out as 47.971 kHz at 700 MHz.
 * Uses cores 1 and 2, FIFO 1 and 2, event slot 2 and DMA window 3.
 * Other BIO pins also snap to the I2S quantum while it runs.
 * bio_i2s_start stops other cores, so start bio_dma after it.
 *
 *   bio_init(FCLK_HZ);
 *   bio_i2s_init(48000);
 *   bio_i2s_queue16(samples, frames);
 *   bio_i2s_start();
 *   ... keep queueing as bio_i2s_space() allows ...
 *   bio_i2s_stop();
 */

#ifndef _HARDWARE_BIO_I2S_H
#define _HARDWARE_BIO_I2S_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Fixed, the BIO programs use these FIFOs by register */
#define BIO_I2S_CORE            1
#define BIO_I2S_FEED_CORE       2
#define BIO_I2S_WINDOW          3

/* BIO pin numbers (BIO 0 to 15 are PB0 to PB15). */
#define BIO_I2S_PIN_DIN         3
#define BIO_I2S_PIN_WS          4
#define BIO_I2S_PIN_BCLK        5

/* Ring size in frames, a power of two. One frame stays free. */
#ifndef BIO_I2S_RING_FRAMES
#define BIO_I2S_RING_FRAMES     1024u
#endif

/* Smallest divider allowed, about 68 kHz at 700 MHz */
#ifndef BIO_I2S_MIN_DIV
#define BIO_I2S_MIN_DIV         80u
#endif

/* How often the feeder checks an empty ring, once a microsecond */
#define BIO_I2S_FEED_DIV        700u

/*
 * Load the programs and set the rate in frames per second.
 * Call bio_init first.
 * Returns 0, or -1 if the rate is out of range or a load failed.
 */
int bio_i2s_init(uint32_t sample_rate);

/* Divider in use, half a BCLK period in fclk cycles */
uint32_t bio_i2s_divider(void);

/* Frame rate in Hz, rounded */
uint32_t bio_i2s_rate(void);

/*
 * Start sending. The clocks start with the first queued frame.
 * A late frame goes out as zeros and counts as an underrun.
 */
void bio_i2s_start(void);

/* Stop both cores and give the pins back. Queued frames are dropped. */
void bio_i2s_stop(void);

/* Frames that can be queued now */
uint32_t bio_i2s_space(void);

/* Queued frames the feeder has not taken yet */
uint32_t bio_i2s_pending(void);

/*
 * Queue 16 bit stereo frames, left then right.
 * Returns how many fit.
 */
uint32_t bio_i2s_queue16(const int16_t *lr, uint32_t frames);

/*
 * Queue 24 bit stereo frames, in the low 24 bits of each word.
 * Returns how many fit.
 */
uint32_t bio_i2s_queue24(const int32_t *lr, uint32_t frames);

/* Queue raw 32 bit slots, left then right. Returns how many fit. */
uint32_t bio_i2s_queue32(const uint32_t *lr, uint32_t frames);

/* Frames sent as zeros since bio_i2s_start */
uint32_t bio_i2s_underruns(void);

#ifdef __cplusplus
}
#endif

#endif /* _HARDWARE_BIO_I2S_H */
