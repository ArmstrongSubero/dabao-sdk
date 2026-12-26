/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * rtos_runaway: a stack that has left SRAM is caught
 *
 * RUNAWAY_DEEP is for baoemu only. Never flash it.
 *
 * Wiring
 *   PB14 (TX) --> USB serial RX
 */

#include "bao.h"
#include "hardware/regs/addressmap.h"
#include "FreeRTOS.h"
#include "task.h"

#ifdef RUNAWAY_DEEP

#ifndef RUNAWAY_FRAME_WORDS
#define RUNAWAY_FRAME_WORDS    4
#endif

#pragma GCC diagnostic ignored "-Winfinite-recursion"

static uint32_t __attribute__((noinline)) deeper(uint32_t n)
{
    volatile uint32_t pad[RUNAWAY_FRAME_WORDS];

    pad[0] = n;
    return deeper(n + 1) + pad[0];
}

static void greedy(void* arg)
{
    (void)arg;
    mini_printf("runaway: calling without end\r\n");
    deeper(1);

    for (;;) { }
}

#else

static void greedy(void* arg)
{
    (void)arg;
    mini_printf("runaway: sp to the bottom of SRAM\r\n");

    __asm__ volatile (
        "csrci mstatus, 8 \n"
        "mv    sp, %0     \n"
        "ecall            \n"
        : : "r" (SRAM_BASE + 64));

    for (;;) { }
}

#endif

static void other(void* arg)
{
    (void)arg;

    for (;;) {
        vTaskDelay(1);
    }
}

int main(void)
{
    bao_init();
    mini_printf("runaway: start\r\n");
    xTaskCreate(other, "other", 256, NULL, 1, NULL);
    xTaskCreate(greedy, "greedy", 256, NULL, 2, NULL);
    vTaskStartScheduler();

    for (;;) { }
}
