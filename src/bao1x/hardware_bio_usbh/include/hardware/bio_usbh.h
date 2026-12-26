/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Low and full speed USB host on one BIO core
 * Keyboards, mice and flash drives. Full speed needs D+ and D- on
 * neighbouring pins.
 *
 * Uses BIO core 3, FIFO 3 and event bits 21 to 23.
 *
 * Wiring
 *   D+ and D- --> BIO pins through 27 ohm, 15 k from each to GND
 *   5V and GND to the socket
 */

#ifndef HARDWARE_BIO_USBH_H
#define HARDWARE_BIO_USBH_H

#include <stdint.h>

#define BIO_USBH_CORE           3u
#define BIO_USBH_DIV            93u     /* a fifth of a bit at 700 MHz */

/* line states from bio_usbh_line_state */
#define BIO_USBH_LINE_NONE      0       /* nothing attached */
#define BIO_USBH_LINE_LOW       1       /* low speed device (D- high) */
#define BIO_USBH_LINE_FULL      2       /* full speed device (D+ high) */
#define BIO_USBH_LINE_BOTH      3       /* both lines high: not a USB state */

/* results of the transfer calls */
#define BIO_USBH_OK             0
#define BIO_USBH_NAK            1
#define BIO_USBH_E_TIMEOUT      (-1)    /* the device said nothing */
#define BIO_USBH_E_STALL        (-2)
#define BIO_USBH_E_CRC          (-3)
#define BIO_USBH_E_PROTOCOL     (-4)
#define BIO_USBH_E_CORE         (-5)    /* the BIO core did not answer */
#define BIO_USBH_E_NODEVICE     (-6)

typedef struct {
    uint32_t transactions;
    uint32_t timeouts;
    uint32_t naks;
    uint32_t crc_errors;
    uint32_t bad_packets;
    uint32_t retries;
} bio_usbh_stats_t;

/*
 * Load the program and start the core, call bio_init first.
 * Pins 0 to 15 are PB0 to PB15, 16 to 31 are PC0 to PC15.
 */
int bio_usbh_init(uint32_t dp_pin, uint32_t dm_pin);
void bio_usbh_stop(void);

/*
 * For starting core 3 together with other cores.
 * Load, start the cores, then call started.
 * stopped is for when the core was stopped elsewhere.
 */
int bio_usbh_load(uint32_t dp_pin, uint32_t dm_pin);
void bio_usbh_started(void);
void bio_usbh_stopped(void);

/*
 * 0 low speed, 1 full speed. An attach sets this by itself.
 * Full speed needs neighbouring pins, the lower one 16 or below.
 */
int bio_usbh_set_speed(int full);
int bio_usbh_speed(void);

int bio_usbh_line_state(void);
int bio_usbh_bus_reset(void);
void bio_usbh_keepalive(int on);

/*
 * Control transfer to endpoint 0, direction from setup[0].
 * Returns the bytes moved, or an error.
 */
int bio_usbh_control(uint8_t addr, const uint8_t setup[8], uint8_t *data, int len);

/*
 * One interrupt IN. Returns the bytes read or an error.
 * *nak is set when the device had nothing.
 */
int bio_usbh_interrupt_in(uint8_t addr, uint8_t ep, int *toggle, uint8_t *data, int max, int *nak);

/* The same, split so a caller never waits: start, then poll done. */
int bio_usbh_in_start(uint8_t addr, uint8_t ep);
int bio_usbh_in_ready(void);
int bio_usbh_in_finish(int *toggle, uint8_t *data, int max, int *nak);

/* Boot keyboard: reset, enumerate, set the boot protocol. */
typedef struct {
    uint8_t addr;
    uint8_t ep;
    uint8_t interval;
    uint8_t config;
    uint8_t interface;
    uint16_t vid, pid;
    int toggle;
} bio_usbh_kbd_t;

int bio_usbh_kbd_attach(bio_usbh_kbd_t *k);
/* Boot mouse, reports are buttons, X and Y */
int bio_usbh_mouse_attach(bio_usbh_kbd_t *k);
int bio_usbh_kbd_set_leds(bio_usbh_kbd_t *k, uint8_t leds);

const bio_usbh_stats_t *bio_usbh_stats(void);

/*
 * Bulk packets, full speed only, up to 64 bytes.
 * bulk_in returns the bytes read, bulk_out returns BIO_USBH_OK.
 * Both retry on a NAK and flip *toggle when done.
 */
int bio_usbh_bulk_in(uint8_t addr, uint8_t ep, int *toggle, uint8_t *data, int max);
int bio_usbh_bulk_out(uint8_t addr, uint8_t ep, int *toggle, const uint8_t *data, int n);
/*
 * CLEAR_FEATURE(ENDPOINT_HALT), bit 7 of ep_address is IN.
 * Set the endpoint's toggle back to 0 after this.
 */
int bio_usbh_clear_halt(uint8_t addr, uint8_t ep_address);

/* USB flash drive, SCSI over Bulk Only Transport, LUN 0 */
#define BIO_USBH_E_CHECK        (-7)    /* the drive failed the command; see sense */

typedef struct {
    uint8_t addr, config, interface, max_lun;
    uint8_t ep_in, ep_out;
    uint16_t mps_in, mps_out;
    uint16_t vid, pid;
    int toggle_in, toggle_out;
    uint32_t tag;                       /* of the last command block */
    uint32_t residue;                   /* last status, or bytes not sent */
    uint32_t blocks;                    /* READ CAPACITY (10) */
    uint32_t block_size;
    uint8_t device_type, removable;     /* INQUIRY */
    char vendor[9], product[17], revision[5];
    uint8_t sense_key, asc, ascq;       /* REQUEST SENSE after a failure */
    uint32_t resets, retries, stalls;
} bio_usbh_msc_t;

/* Find a flash drive and get it ready. Returns 0 or an error. */
int bio_usbh_msc_attach(bio_usbh_msc_t *m);
uint32_t bio_usbh_msc_block_count(const bio_usbh_msc_t *m);
uint32_t bio_usbh_msc_block_size(const bio_usbh_msc_t *m);
/*
 * Read or write count blocks from lba. Returns 0 or an error.
 * BIO_USBH_E_CHECK leaves the sense in m.
 */
int bio_usbh_msc_read(bio_usbh_msc_t *m, uint32_t lba, uint32_t count, void *buf);
int bio_usbh_msc_write(bio_usbh_msc_t *m, uint32_t lba, uint32_t count, const void *buf);

/*
 * One SCSI command with len bytes of data, dir_in 1 for a read.
 * Retries up to three times.
 */
int bio_usbh_msc_command(bio_usbh_msc_t *m, const uint8_t *cb, int cblen, int dir_in,
    void *data, uint32_t len);
int bio_usbh_msc_inquiry(bio_usbh_msc_t *m);
int bio_usbh_msc_test_unit_ready(bio_usbh_msc_t *m);
int bio_usbh_msc_request_sense(bio_usbh_msc_t *m);
int bio_usbh_msc_read_capacity(bio_usbh_msc_t *m);
/* Bulk Only Mass Storage Reset and clear halt on both endpoints. */
int bio_usbh_msc_reset(bio_usbh_msc_t *m);

/*
 * Attach whatever is plugged in.
 * Returns the types found as the bits below, or an error.
 */
#define BIO_USBH_DEV_KEYBOARD   1
#define BIO_USBH_DEV_MOUSE      2
#define BIO_USBH_DEV_DRIVE      4

typedef struct {
    int types;
    uint16_t vid, pid;
    uint8_t full_speed;
    uint8_t interfaces;
    uint8_t if_class, if_subclass, if_protocol;    /* of the first interface */
    bio_usbh_kbd_t kbd;
    bio_usbh_kbd_t mouse;
    bio_usbh_msc_t drive;
} bio_usbh_device_t;

int bio_usbh_attach(bio_usbh_device_t *d);

/* Supplied by the program: wait this many microseconds. */
void bio_usbh_delay_us(uint32_t us);

#endif
