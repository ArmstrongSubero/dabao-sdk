/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Interrupt dispatch for the Baochip-1x
 * 20 IRQ arrays of up to 16 events, plus Timer0.
 * The handler gets EV_PENDING and clears the bits it used.
 *
 *   irq_init();
 *   irq_set_handler(IRQ_TIMER0, my_timer_handler);
 *   irq_enable(IRQ_TIMER0);
 */

#ifndef _HARDWARE_IRQ_H
#define _HARDWARE_IRQ_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* IRQ sources, 0 to 19 are the arrays and 30 is Timer0 */
#define IRQ_ARRAY0      0   /* MDMA, BIO */
#define IRQ_ARRAY1      1   /* USB */
#define IRQ_ARRAY2      2   /* QFC, MDMA, Mailbox, AO wakeup */
#define IRQ_ARRAY3      3   /* Crypto (TRNG, AES, PKE, Hash) */
#define IRQ_ARRAY4      4   /* Crypto dupes */
#define IRQ_UART        5   /* UART (all 4 UARTs) */
#define IRQ_SPI         6   /* SPI master (all 4 SPIMs) */
#define IRQ_I2C         7   /* I2C (all 4 I2Cs) */
#define IRQ_ARRAY8      8   /* SDIO, I2S, Camera, ADC, Filter */
#define IRQ_ARRAY9      9   /* SCIF, SPI slave, PWM */
#define IRQ_ARRAY10    10   /* IOX (GPIO), USB, SDDC, BIO */
#define IRQ_ARRAY11    11   /* I2S dupes */
#define IRQ_I2C_ERR    12   /* I2C NACK/error */
#define IRQ_ARRAY13    13   /* Bus errors, SCE errors, security */
#define IRQ_ARRAY14    14   /* UART2/3 dupes, TRNG done dupe */
#define IRQ_ARRAY15    15   /* Security sensor */
#define IRQ_ARRAY16    16   /* Camera, I2S, SPIM1/2, I2C0 dupes */
#define IRQ_ARRAY17    17   /* I2C1, BIO, QFC, ADC, IOX dupes */
#define IRQ_ARRAY18    18   /* BIO, I2C2, I2C NACK/err dupes */
#define IRQ_ARRAY19    19   /* Mailbox, BIO, SDIO dupes */
#define IRQ_TICKTIMER  20
#define IRQ_TIMER0     30

/* UART events in IRQ_UART, four per UART */
#define UART0_EVT_RX        (1 << 0)
#define UART0_EVT_TX        (1 << 1)
#define UART0_EVT_RX_CHAR   (1 << 2)
#define UART0_EVT_ERR       (1 << 3)
#define UART1_EVT_RX        (1 << 4)
#define UART1_EVT_TX        (1 << 5)
#define UART2_EVT_RX        (1 << 8)
#define UART2_EVT_TX        (1 << 9)
#define UART2_EVT_RX_CHAR   (1 << 10)
#define UART2_EVT_ERR       (1 << 11)
#define UART3_EVT_RX        (1 << 12)
#define UART3_EVT_TX        (1 << 13)

/* SPI events in IRQ_SPI, four per SPI */
#define SPIM0_EVT_RX        (1 << 0)
#define SPIM0_EVT_TX        (1 << 1)
#define SPIM0_EVT_CMD       (1 << 2)
#define SPIM0_EVT_EOT       (1 << 3)
#define SPIM2_EVT_RX        (1 << 8)
#define SPIM2_EVT_TX        (1 << 9)
#define SPIM2_EVT_CMD       (1 << 10)
#define SPIM2_EVT_EOT       (1 << 11)

/* I2C events in IRQ_I2C, four per I2C */
#define I2C0_EVT_RX         (1 << 0)
#define I2C0_EVT_TX         (1 << 1)
#define I2C0_EVT_CMD        (1 << 2)
#define I2C0_EVT_EOT        (1 << 3)

/* pending is EV_PENDING for an array and 1 for Timer0 */
typedef void (*irq_handler_t)(uint32_t pending);

/* Set up mtvec and turn interrupts on, call it once */
void irq_init(void);

/* Set the handler for a source, or NULL to remove it */
void irq_set_handler(uint32_t irq_no, irq_handler_t handler);

/* Enable a source and all of its events */
void irq_enable(uint32_t irq_no);

/* Enable some events of an array */
void irq_enable_events(uint32_t irq_no, uint32_t event_mask);

/* Disable a source */
void irq_disable(uint32_t irq_no);

#ifdef __cplusplus
}
#endif

#endif