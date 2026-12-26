/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB flash drive on the BIO
 * Lists the root folder, then writes BAOTEST.BIN and reads it back
 *
 * Same wiring as bio_usbh_kbd. BAOTEST.BIN is overwritten.
 * Use a separate supply if the drive needs more current.
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"
#include "ff.h"
#include "diskio.h"

#define TEST_NAME   "BAOTEST.BIN"
#define TEST_SIZE   32768u
#define RAW_BLOCKS  128u

static bio_usbh_msc_t drive;
static int drive_ok;
static FATFS fs;
static FIL fil;
static DIR dir;
static FILINFO fno;
static uint8_t buf[4096];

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

// helpers

static uint32_t fnv(uint32_t h, const uint8_t *p, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) {
        h = (h ^ p[i]) * 16777619u;
    }
    return h;
}

static uint8_t pattern(uint32_t i) {
    return (uint8_t)(i * 7u + (i >> 8));
}

static uint32_t kbps(uint32_t bytes, uint32_t ms) {
    return ms ? (uint32_t)((uint64_t)bytes * 1000u / 1024u / ms) : 0;
}

// no C library here: names are short and end in 0
static int same_name(const char *a, const char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static uint32_t now_ms(void) {
    return (uint32_t)millis();
}

static void stop(const char *what, int code) {
    mini_printf("%s failed: %d\r\n", what, code);
    if (code == BIO_USBH_E_CHECK) {
        mini_printf("sense key %x asc %x ascq %x\r\n", drive.sense_key, drive.asc, drive.ascq);
    }
    for (;;) {
        delay_ms(1000);
        mini_printf("stopped\r\n");
    }
}

// Reads the largest file in the root folder: size, checksum, speed.
static void read_file(const char *name, uint32_t size) {
    UINT got;
    uint32_t h = 2166136261u, total = 0;
    FRESULT fr = f_open(&fil, name, FA_READ);
    if (fr != FR_OK) {
        stop("open", (int)fr);
    }
    mini_printf("reading %s ...\r\n", name);
    uint32_t t0 = now_ms(), shown = 0;
    for (;;) {
        fr = f_read(&fil, buf, sizeof(buf), &got);
        if (fr != FR_OK) {
            stop("read", (int)fr);
        }
        if (got == 0) {
            break;
        }
        h = fnv(h, buf, got);
        total += got;
        if (total - shown >= 65536u) {
            mini_printf("  %u of %u bytes\r\n", total, size);
            shown = total;
        }
    }
    uint32_t ms = now_ms() - t0;
    f_close(&fil);
    mini_printf("file %s: %u bytes, fnv1a %08x\r\n", name, total, h);
    mini_printf("file read: %u bytes in %u ms, %u KB/s\r\n", total, ms, kbps(total, ms));
}

static void write_test(void) {
    UINT done;
    FRESULT fr = f_open(&fil, TEST_NAME, FA_CREATE_ALWAYS | FA_WRITE);
    if (fr != FR_OK) {
        stop("create " TEST_NAME, (int)fr);
    }
    mini_printf("writing %s, %u bytes ...\r\n", TEST_NAME, TEST_SIZE);
    uint32_t t0 = now_ms();
    for (uint32_t at = 0; at < TEST_SIZE; at += sizeof(buf)) {
        for (uint32_t i = 0; i < sizeof(buf); i++) {
            buf[i] = pattern(at + i);
        }
        fr = f_write(&fil, buf, sizeof(buf), &done);
        if (fr != FR_OK || done != sizeof(buf)) {
            stop("write", (int)fr);
        }
    }
    fr = f_close(&fil);
    if (fr != FR_OK) {
        stop("close", (int)fr);
    }
    uint32_t ms = now_ms() - t0;
    mini_printf("file write: %u bytes in %u ms, %u KB/s\r\n", TEST_SIZE, ms, kbps(TEST_SIZE, ms));

    uint32_t bad = 0, total = 0;
    fr = f_open(&fil, TEST_NAME, FA_READ);
    if (fr != FR_OK) {
        stop("reopen", (int)fr);
    }
    for (;;) {
        fr = f_read(&fil, buf, sizeof(buf), &done);
        if (fr != FR_OK) {
            stop("read back", (int)fr);
        }
        if (done == 0) {
            break;
        }
        for (uint32_t i = 0; i < done; i++) {
            bad += buf[i] != pattern(total + i);
        }
        total += done;
    }
    f_close(&fil);
    mini_printf("read back %s: %u bytes, %u bad\r\n", TEST_NAME, total, bad);
}

int main(void) {
    FRESULT fr;
    int r;

    bao_init();
    (void)cycles_per_us();
    mini_printf("\r\nbio_usbh_msc\r\n");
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
    mini_printf("drive %x:%x, bulk in %u, bulk out %u, %u byte packets\r\n",
        drive.vid, drive.pid, drive.ep_in, drive.ep_out, drive.mps_in);
    mini_printf("inquiry: vendor '%s' product '%s' revision '%s'\r\n",
        drive.vendor, drive.product, drive.revision);
    uint32_t blocks = bio_usbh_msc_block_count(&drive);
    uint32_t bsize = bio_usbh_msc_block_size(&drive);
    mini_printf("capacity: %u blocks of %u bytes, %u MB\r\n", blocks, bsize,
        (uint32_t)((uint64_t)blocks * bsize / 1048576u));
    if (bsize != 512) {
        stop("block size 512", (int)bsize);
    }

    // block 0, and the raw read speed over the first blocks
    r = bio_usbh_msc_read(&drive, 0, 1, buf);
    if (r != 0) {
        stop("read block 0", r);
    }
    mini_printf("block 0: %02x %02x %02x ... signature %02x%02x, ", buf[0], buf[1], buf[2], buf[510], buf[511]);
    if (buf[0] == 0xEB || buf[0] == 0xE9) {
        mini_printf("a boot sector\r\n");
    } else {
        mini_printf("partition 1 type %02x start %u size %u\r\n", buf[450],
            buf[454] | (buf[455] << 8) | (buf[456] << 16) | ((uint32_t)buf[457] << 24),
            buf[458] | (buf[459] << 8) | (buf[460] << 16) | ((uint32_t)buf[461] << 24));
    }
    uint32_t t0 = now_ms();
    for (uint32_t b = 0; b < RAW_BLOCKS; b += sizeof(buf) / 512u) {
        r = bio_usbh_msc_read(&drive, b, sizeof(buf) / 512u, buf);
        if (r != 0) {
            stop("read blocks", r);
        }
    }
    uint32_t ms = now_ms() - t0;
    mini_printf("raw read: %u blocks in %u ms, %u KB/s\r\n", RAW_BLOCKS, ms, kbps(RAW_BLOCKS * 512u, ms));

    fr = f_mount(&fs, "", 1);
    if (fr != FR_OK) {
        stop("mount", (int)fr);
    }
    mini_printf("volume: FAT%s, %u byte clusters\r\n",
        fs.fs_type == FS_FAT32 ? "32" : fs.fs_type == FS_FAT16 ? "16" : "12", (uint32_t)fs.csize * 512u);

    fr = f_opendir(&dir, "/");
    if (fr != FR_OK) {
        stop("open root", (int)fr);
    }
    mini_printf("root folder:\r\n");
    char big[13] = "";
    uint32_t big_size = 0;
    int files = 0;
    for (;;) {
        fr = f_readdir(&dir, &fno);
        if (fr != FR_OK) {
            stop("list", (int)fr);
        }
        if (fno.fname[0] == 0) {
            break;
        }
        files++;
        if (fno.fattrib & AM_DIR) {
            mini_printf("  %s/\r\n", fno.fname);
        } else {
            mini_printf("  %s %u\r\n", fno.fname, (uint32_t)fno.fsize);
            if ((uint32_t)fno.fsize > big_size && !same_name(fno.fname, TEST_NAME)) {
                big_size = (uint32_t)fno.fsize;
                for (int i = 0; i < 13; i++) {
                    big[i] = fno.fname[i];
                }
            }
        }
    }
    f_closedir(&dir);
    mini_printf("%d entries\r\n", files);

    if (big_size > 0) {
        read_file(big, big_size);
    } else {
        mini_printf("no file to read\r\n");
    }
    write_test();

    DWORD free_clusters;
    FATFS *pfs;
    if (f_getfree("", &free_clusters, &pfs) == FR_OK) {
        mini_printf("free: %u KB\r\n", (uint32_t)((uint64_t)free_clusters * pfs->csize / 2u));
    }
    const bio_usbh_stats_t *st = bio_usbh_stats();
    mini_printf("host: transactions %u timeouts %u naks %u crc %u bad %u retries %u\r\n",
        st->transactions, st->timeouts, st->naks, st->crc_errors, st->bad_packets, st->retries);
    mini_printf("bot: resets %u retries %u stalls %u\r\n", drive.resets, drive.retries, drive.stalls);
    mini_printf("done\r\n");
    for (;;) {
        delay_ms(1000);
    }
}
