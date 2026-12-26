/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * USB host for a keyboard, a mouse or a flash drive on one port
 *
 * Wiring
 *   PB11 --> D+ and 10 k to GND
 *   PB12 --> D- and 10 k to GND
 *   5V and GND to the socket
 */

#include "bao.h"
#include "hardware/bio.h"
#include "hardware/gpio.h"
#include "hardware/bio_usbh.h"
#include "ff.h"
#include "diskio.h"

static bio_usbh_device_t dev;
static int drive_ok;
static FATFS fs;
static DIR dir;
static FILINFO fno;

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
    int r = bio_usbh_msc_read(&dev.drive, (uint32_t)sector, count, buff);
    return r == 0 ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !drive_ok) {
        return RES_NOTRDY;
    }
    int r = bio_usbh_msc_write(&dev.drive, (uint32_t)sector, count, buff);
    return r == 0 ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv != 0 || !drive_ok) {
        return RES_NOTRDY;
    }
    switch (cmd) {
    case CTRL_SYNC:
        return RES_OK;
    case GET_SECTOR_COUNT:
        *(LBA_t *)buff = bio_usbh_msc_block_count(&dev.drive);
        return RES_OK;
    case GET_SECTOR_SIZE:
        *(WORD *)buff = (WORD)bio_usbh_msc_block_size(&dev.drive);
        return RES_OK;
    case GET_BLOCK_SIZE:
        *(DWORD *)buff = 1;
        return RES_OK;
    default:
        return RES_PARERR;
    }
}

// keyboard

static char key_char(uint8_t code, int shift) {
    static const char digits[] = "1234567890";
    static const char shifted[] = "!@#$%^&*()";

    if (code >= 0x04 && code <= 0x1D) {
        return (char)((shift ? 'A' : 'a') + (code - 0x04));
    }
    if (code >= 0x1E && code <= 0x27) {
        return shift ? shifted[code - 0x1E] : digits[code - 0x1E];
    }
    if (code == 0x2C) {
        return ' ';
    }
    return 0;
}

static void show_keys(const uint8_t *now, const uint8_t *before) {
    int shift = (now[0] & 0x22) != 0;

    for (int i = 2; i < 8; i++) {
        uint8_t code = now[i];
        int held = 0;
        for (int j = 2; j < 8; j++) {
            if (before[j] == code) {
                held = 1;
            }
        }
        if (code < 4 || held) {
            continue;
        }
        char c = key_char(code, shift);
        if (c) {
            mini_printf("key '%c' (code %x)\r\n", c, code);
        } else if (code == 0x28) {
            mini_printf("key Enter\r\n");
        } else {
            mini_printf("key code %x\r\n", code);
        }
    }
    if (now[0] != before[0]) {
        mini_printf("modifiers %x\r\n", now[0]);
    }
}

// mouse

static int mouse_x;
static int mouse_y;

static void show_mouse(const uint8_t *r) {
    int dx = (int8_t)r[1];
    int dy = (int8_t)r[2];

    mouse_x += dx;
    mouse_y += dy;
    mini_printf("mouse L%u R%u M%u dx %d dy %d at %d,%d\r\n",
        r[0] & 1u,
        (r[0] >> 1) & 1u,
        (r[0] >> 2) & 1u,
        dx, dy, mouse_x, mouse_y);
}

// Read the keyboard and mouse of one device until it stops answering
static void run_hid(void) {
    uint8_t report[8];
    uint8_t last[8] = {0};
    int bad = 0;

    mouse_x = 0;
    mouse_y = 0;
    while (bad < 5) {
        if (dev.types & BIO_USBH_DEV_KEYBOARD) {
            int nak;
            int n = bio_usbh_interrupt_in(dev.kbd.addr, dev.kbd.ep,
                &dev.kbd.toggle, report, 8, &nak);
            if (n < 0) {
                bad++;
            } else {
                bad = 0;
                if (!nak && n >= 8) {
                    show_keys(report, last);
                    for (int i = 0; i < 8; i++) {
                        last[i] = report[i];
                    }
                }
            }
        }
        if (dev.types & BIO_USBH_DEV_MOUSE) {
            int nak;
            int n = bio_usbh_interrupt_in(dev.mouse.addr, dev.mouse.ep,
                &dev.mouse.toggle, report, 8, &nak);
            if (n < 0) {
                bad++;
            } else {
                bad = 0;
                if (!nak && n >= 3) {
                    show_mouse(report);
                }
            }
        }
        delay_ms(8);
    }
}

// flash drive

static void run_drive(void) {
    bio_usbh_msc_t *m = &dev.drive;
    uint32_t mb = m->blocks / (1048576u / m->block_size);

    mini_printf("drive '%s' '%s', %u MB\r\n", m->vendor, m->product, mb);
    drive_ok = 1;

    FRESULT fr = f_mount(&fs, "", 1);
    if (fr != FR_OK) {
        mini_printf("mount failed: %d\r\n", (int)fr);
    } else {
        fr = f_opendir(&dir, "/");
    }
    if (fr == FR_OK) {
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
    }
    mini_printf("safe to unplug\r\n");

    int bad = 0;
    while (bad < 3) {
        delay_ms(500);
        if (bio_usbh_msc_test_unit_ready(m) == 0) {
            bad = 0;
        } else {
            bad++;
        }
    }
    f_mount(0, "", 0);
    drive_ok = 0;
}

// anything else

static void run_other(void) {
    mini_printf("not a keyboard, mouse or drive\r\n");
    mini_printf("first interface: class %x subclass %x protocol %x\r\n",
        dev.if_class, dev.if_subclass, dev.if_protocol);

    for (;;) {
        delay_ms(500);
        bio_usbh_keepalive(0);
        delay_ms(2);
        if (bio_usbh_line_state() == BIO_USBH_LINE_NONE) {
            return;
        }
    }
}

int main(void) {
    bao_init();
    (void)cycles_per_us();
    mini_printf("\r\nbio_usbh_auto\r\n");
    if (bio_init(700000000u) != 0) {
        mini_printf("bio_init failed\r\n");
        return 1;
    }
    if (bio_usbh_init(11, 12) != 0) {
        mini_printf("bio_usbh_init failed\r\n");
        return 1;
    }

    for (;;) {
        mini_printf("waiting for a device on PB11 and PB12\r\n");
        int types;
        for (;;) {
            types = bio_usbh_attach(&dev);
            if (types >= 0) {
                break;
            }
            if (types != BIO_USBH_E_NODEVICE) {
                mini_printf("attach: %d\r\n", types);
            }
            delay_ms(100);
        }

        mini_printf("device %x:%x, %s speed, %u interface(s)\r\n",
            dev.vid, dev.pid,
            dev.full_speed ? "full" : "low",
            dev.interfaces);
        if (types & BIO_USBH_DEV_KEYBOARD) {
            mini_printf("found: keyboard\r\n");
        }
        if (types & BIO_USBH_DEV_MOUSE) {
            mini_printf("found: mouse\r\n");
        }
        if (types & BIO_USBH_DEV_DRIVE) {
            mini_printf("found: flash drive\r\n");
        }

        if (types & BIO_USBH_DEV_DRIVE) {
            run_drive();
        } else if (types != 0) {
            run_hid();
        } else {
            run_other();
        }
        mini_printf("device gone\r\n");
        delay_ms(200);
    }
}
