/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Clear every pending event at startup
 * trap_dispatch only runs with interrupts on, so without this the events
 * boot1 leaves behind stay pending.
 */

#include <stdint.h>

/* Same table as irq.c */
static const uint32_t ev_array_base[20] = {
    0xE0004000UL,  /*  0: MDMA, BIO                        */
    0xE0005000UL,  /*  1: USB                              */
    0xE0010000UL,  /*  2: QFC, MDMA, Mailbox, AO wakeup    */
    0xE0011000UL,  /*  3: Crypto                           */
    0xE0012000UL,  /*  4: Crypto dupes                     */
    0xE0013000UL,  /*  5: UART                             */
    0xE0014000UL,  /*  6: SPI master                       */
    0xE0015000UL,  /*  7: I2C                              */
    0xE0016000UL,  /*  8: SDIO, I2S, Camera, ADC           */
    0xE0017000UL,  /*  9: SCIF, SPI slave, PWM             */
    0xE0006000UL,  /* 10: IOX, USB, SDDC, BIO              */
    0xE0007000UL,  /* 11: I2S dupes                        */
    0xE0008000UL,  /* 12: I2C NACK/error                   */
    0xE0009000UL,  /* 13: Bus errors, SCE errors           */
    0xE000A000UL,  /* 14: UART2/3 dupes, TRNG              */
    0xE000B000UL,  /* 15: Security sensor                  */
    0xE000C000UL,  /* 16: Camera, I2S, SPIM dupes          */
    0xE000D000UL,  /* 17: I2C1, BIO, QFC, ADC dupes        */
    0xE000E000UL,  /* 18: BIO, I2C2, I2C NACK dupes        */
    0xE000F000UL,  /* 19: Mailbox, BIO, SDIO dupes         */
};

#define EV_PENDING_OFF   0x10
#define EV_ENABLE_OFF    0x14

/* Timer0. 0x40043000 is the ATimer, a different block. */
#define TIMER0_BASE      0xE001C000UL
#define TIMER0_EV_PEND   (*(volatile uint32_t *)(TIMER0_BASE + 0x18))

/** @brief Clear every pending event and disable every source.
 *  @req REQ-DABAO-EVENTS-0001 */
void bao_events_clear(void)
{
    uint32_t i;

    for (i = 0; i < 20u; i++) {
        volatile uint32_t *pend =
            (volatile uint32_t *)(ev_array_base[i] + EV_PENDING_OFF);
        volatile uint32_t *en =
            (volatile uint32_t *)(ev_array_base[i] + EV_ENABLE_OFF);

        *en = 0u;             /* stop new ones arriving first */
        *pend = *pend;        /* write one to clear whatever is set */
    }

    TIMER0_EV_PEND = 1u;
}
