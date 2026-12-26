/*
 * rtos_hooks: the idle hook, the tick hook and the malloc failed hook
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 */

#include "../../third_party/freertos/tests/rtos_test.h"
#include "FreeRTOS.h"
#include "task.h"

static volatile uint32_t idle_calls, tick_calls, malloc_fails;
static volatile uint32_t open_calls;

/* The block that keeps a program out of the boot chain region, see crt0.S */
static bool block_on(void)
{
    uint32_t state;
    __asm volatile ("csrr %0, mstatus" : "=r"(state));
    return (state & 0x21800u) == 0x20000u;
}

void vApplicationIdleHook(void) { idle_calls++; open_calls += !block_on(); }
void vApplicationTickHook(void) { tick_calls++; open_calls += !block_on(); }
void vApplicationMallocFailedHook(void) { malloc_fails++; }

static void spinner(void* arg)
{
    (void)arg;
    for (;;) { }
}

static void runner(void* arg)
{
    (void)arg;
    mini_printf("rtos_hooks: start\r\n");

    uint32_t t0 = tick_calls;
    TickType_t k0 = xTaskGetTickCount();
    vTaskDelay(500);
    uint32_t ticks = tick_calls - t0;
    TickType_t kernel = xTaskGetTickCount() - k0;
    check("the tick hook ran once for every tick", ticks == kernel && ticks >= 500 && ticks <= 501);

    check("the idle hook ran while every task was blocked", idle_calls > 100);
    check("the boot chain block is on in a task and in both hooks", block_on() && open_calls == 0);

    TaskHandle_t spin_h;
    xTaskCreate(spinner, "spinner", 256, NULL, 1, &spin_h);
    uint32_t i0 = idle_calls;
    vTaskDelay(100);
    uint32_t while_busy = idle_calls - i0;
    vTaskDelete(spin_h);
    vTaskDelay(5);
    i0 = idle_calls;
    vTaskDelay(20);
    uint32_t after = idle_calls - i0;
    check("the idle hook stops while a task above idle never blocks", while_busy == 0);
    check("and runs again once that task is gone", after > 0);

    size_t heap = xPortGetFreeHeapSize();
    void* p = pvPortMalloc(heap + 1024);
    check("an allocation bigger than the heap fails and calls the hook once", p == NULL && malloc_fails == 1);
    TaskHandle_t h = NULL;
    BaseType_t r = xTaskCreate(spinner, "huge", 60000, NULL, 1, &h);
    check("a task too big for the heap is refused and calls the hook again",
          r == errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY && h == NULL && malloc_fails == 2);
    check("the heap is unchanged by the failures", xPortGetFreeHeapSize() == heap);
    mini_printf("     tick hook %u in 500 ticks, idle hook %u calls, malloc failed hook %u\r\n",
                (uint32_t)ticks, (uint32_t)idle_calls, (uint32_t)malloc_fails);

    result();
    vTaskSuspend(NULL);
}

int main(void)
{
    bao_init();
    xTaskCreate(runner, "runner", 512, NULL, 2, NULL);
    vTaskStartScheduler();

    for (;;) { }
}
