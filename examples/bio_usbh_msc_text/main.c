/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Write DABAO.TXT to a USB flash drive and read it back
 * Same wiring as bio_usbh_kbd. DABAO.TXT is replaced.
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"
#include "ff.h"
#include "diskio.h"

#define TEXT_NAME   "DABAO.TXT"

static const char text[] =
    "Hello from the Dabao.\r\n"
    "This file was written by a Baochip-1x over USB.\r\n"
    "One BIO core is the whole USB host port.\r\n"
    "Armstrong Subero, December 2026.\r\n";

static bio_usbh_msc_t drive;
static int drive_ok;
static FATFS fs;
static FIL fil;
static DIR dir;
static FILINFO fno;
static char back[256];

void bio_usbh_delay_us(uint32_t us) {
    delay_us(us);
}

// FatFS disk functions on the flash drive

DSTATUS disk_status(BYTE pdrv) {
    return (pdrv == 0 && drive_ok) ? 0 : STA_NOINIT;
}

DSTATUS disk_initialize(BYTE pdrv) {
    return disk_status(pdrv);
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !drive_ok) {
        return RES_NOTRDY;
    }
    return bio_usbh_msc_read(&drive, (uint32_t)sector, count, buff) == 0 ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !drive_ok) {
        return RES_NOTRDY;
    }
    return bio_usbh_msc_write(&drive, (uint32_t)sector, count, buff) == 0 ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv != 0 || !drive_ok) {
        return RES_NOTRDY;
    }
    switch (cmd) {
    case CTRL_SYNC:
        return RES_OK;              /* every write waited for its status */
    case GET_SECTOR_COUNT:
        *(LBA_t *)buff = bio_usbh_msc_block_count(&drive);
        return RES_OK;
    case GET_SECTOR_SIZE:
        *(WORD *)buff = (WORD)bio_usbh_msc_block_size(&drive);
        return RES_OK;
    case GET_BLOCK_SIZE:
        *(DWORD *)buff = 1;
        return RES_OK;
    default:
        return RES_PARERR;
    }
}

static void stop(const char *what, int code) {
    mini_printf("%s failed: %d\r\n", what, code);
    for (;;) {
        delay_ms(1000);
        mini_printf("stopped\r\n");
    }
}

int main(void) {
    FRESULT fr;
    UINT n;
    int r;

    bao_init();
    (void)cycles_per_us();
    mini_printf("\r\nbio_usbh_msc_text\r\n");
    if (bio_init(700000000u) != 0) {
        mini_printf("bio_init failed\r\n");
        return 1;
    }
    if (bio_usbh_init(11, 12) != 0) {
        mini_printf("bio_usbh_init failed\r\n");
        return 1;
    }
    mini_printf("waiting for a drive on PB11 and PB12\r\n");
    for (;;) {
        r = bio_usbh_msc_attach(&drive);
        if (r == 0) {
            break;
        }
        mini_printf("attach: %d\r\n", r);
        delay_ms(200);
    }
    drive_ok = 1;
    mini_printf("drive: '%s' '%s'\r\n", drive.vendor, drive.product);

    fr = f_mount(&fs, "", 1);
    if (fr != FR_OK) {
        stop("mount", (int)fr);
    }
    mini_printf("mounted\r\n");

    uint32_t len = (uint32_t)sizeof(text) - 1u;
    mini_printf("writing %s, %u bytes ...\r\n", TEXT_NAME, len);
    fr = f_open(&fil, TEXT_NAME, FA_WRITE | FA_CREATE_ALWAYS);
    if (fr != FR_OK) {
        stop("create", (int)fr);
    }
    fr = f_write(&fil, text, len, &n);
    if (fr != FR_OK || n != len) {
        stop("write", (int)fr);
    }
    fr = f_close(&fil);
    if (fr != FR_OK) {
        stop("close", (int)fr);
    }
    mini_printf("written and closed\r\n");

    fr = f_open(&fil, TEXT_NAME, FA_READ);
    if (fr != FR_OK) {
        stop("open", (int)fr);
    }
    fr = f_read(&fil, back, sizeof(back) - 1u, &n);
    if (fr != FR_OK) {
        stop("read", (int)fr);
    }
    f_close(&fil);
    back[n] = 0;
    mini_printf("read back %u bytes:\r\n", (uint32_t)n);
    mini_printf("----\r\n%s----\r\n", back);

    int same = n == len;
    for (uint32_t i = 0; same && i < len; i++) {
        same = back[i] == text[i];
    }
    mini_printf("%s\r\n", same ? "matches what was written" : "DIFFERENT from what was written");

    fr = f_opendir(&dir, "/");
    if (fr != FR_OK) {
        stop("open root", (int)fr);
    }
    mini_printf("root folder:\r\n");
    for (;;) {
        fr = f_readdir(&dir, &fno);
        if (fr != FR_OK || fno.fname[0] == 0) {
            break;
        }
        if (fno.fattrib & AM_DIR) {
            mini_printf("  %s/\r\n", fno.fname);
        } else {
            mini_printf("  %s %u\r\n", fno.fname, (uint32_t)fno.fsize);
        }
    }
    f_closedir(&dir);

    const bio_usbh_stats_t *st = bio_usbh_stats();
    mini_printf("host: transactions %u timeouts %u naks %u crc %u bad %u retries %u\r\n",
        st->transactions, st->timeouts, st->naks, st->crc_errors, st->bad_packets, st->retries);
    mini_printf("done, safe to unplug\r\n");
    for (;;) {
        delay_ms(1000);
    }
}
