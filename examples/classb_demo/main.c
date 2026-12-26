/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Class B demo
 * Self tests at start up, then in slices every 10 ms
 */

#include "bao.h"
#include "hardware/wdt.h"

#define CLASSB_WATCHDOG_MS 250u
#include "classb.h"

#define PASS_MS 10u

void classb_fail_safe(uint32_t code)
{
    mini_printf("SELF TEST FAILED, code 0x%x: safe state\r\n", code);

    while (1) {
        wdt_feed();
    }
}

int main(void)
{
    uint32_t passes = 0;
    uint32_t next;

    bao_init();
    mini_printf("\r\nBao Class B demo\r\n");

    classb_startup();
    mini_printf("self tests passed, image crc 0x%08x\r\n", classb_image_crc);
    next = (uint32_t)millis();

    while (1) {
        classb_run();
        passes++;

        if (passes % 100u == 0u) {
            mini_printf("%u passes, ram rounds %u, image rounds %u\r\n",
                        passes, classb_ram_cycles, classb_flash_cycles);
        }

        next += PASS_MS;

        while ((int32_t)((uint32_t)millis() - next) < 0) {
        }
    }
}
