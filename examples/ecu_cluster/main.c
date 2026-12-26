/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bao ECU instrument cluster node
 * Shows the engine node's signals on a 480x320 ST7796S panel
 *
 * Wiring
 *   PB4 (BIO4) --> transceiver CTX
 *   PB5 (BIO5) <-- transceiver CRX
 *   PB14 (TX)  --> USB serial RX
 *   Panel SCK PC0, MOSI PC1, CS PC3, RS (DC) PB2, RST PB3
 *   Panel VCC and BLK to 3V3, GND to GND
 */

#include "bao.h"
#include "hardware/irq.h"
#include "hardware/timer.h"
#include "hardware/gpio.h"

#define ECU_NODE ECU_NODE_CLUSTER
#define CAN_RX_FROM_QUEUE

#include "ComStack_Cfg.h"
#include "Can.h"
#include "CanIf.h"
#include "PduR.h"
#include "SecOC.h"
#include "Com.h"
#include "KeyM.h"
#include "cluster_display.h"

#define CAN_TX_PIN      4u
#define CAN_RX_PIN      5u
#define FORGET_PIN      12u

#define KEY_FIRST_MS    300u
#define KEY_STUCK_MS    1500u
#define CAN_BITRATE     500000u
#define SERVICE_HZ      4000u
#define REFUSED_SHOW_MS 2000u
#define RESTART_SHOW_MS 3000u

static void on_tick(uint32_t pending)
{
    (void)pending;
    Can_RxService();
}

static void tick_start(void)
{
    uint32_t cycles = ACLK_HZ / SERVICE_HZ;

    TIMER0_EN = 0;
    TIMER0_EV_ENABLE = 0;
    TIMER0_EV_PENDING = 1;
    memory_fence();
    TIMER0_LOAD = cycles;
    TIMER0_RELOAD = cycles;
    TIMER0_EV_ENABLE = 1;
    memory_fence();

    csr_write_mim(csr_read_mim() | (1 << TIMER0_IRQ));
    __asm__ volatile ("csrs " BAO_CSR_IE ", %0" :: "r"(1 << BAO_EXT_IE_BIT));
    __asm__ volatile ("csrsi " BAO_CSR_STATUS ", " BAO_STATUS_IE_IMM);
    TIMER0_EN = 1;
}

static uint32_t get(uint8_t signal)
{
    uint32_t value = 0;

    Com_ReceiveSignal(signal, &value);
    return value;
}

static void key_report(void)
{
    uint32_t events = KeyM_TakeEvents();

    if (events & KEYM_EV_UNPAIRED) {
        mini_printf("key: pairing forgotten\r\n");
    }
    if (events & KEYM_EV_PAIRED) {
        mini_printf("key: paired with the engine\r\n");
    }
    if (events & KEYM_EV_PAIR_REFUSED) {
        mini_printf("key: REFUSED pairing, this cluster is paired with"
                    " another engine\r\n");
    }
    if (events & KEYM_EV_KEY) {
        mini_printf("key: agreed with the engine, number %u\r\n",
                    keym_keys_agreed);
    }
    if (events & KEYM_EV_BAD_SIGNATURE) {
        mini_printf("key: REFUSED, signature is not the paired"
                    " engine's\r\n");
    }
    if (events & KEYM_EV_HW) {
        mini_printf("key: exchange failed\r\n");
    }
}

static void report(uint32_t events)
{
    if (events & SECOC_EV_STATUS_LOST) {
        mini_printf("status lost, asking the engine\r\n");
    }
    if (events & SECOC_EV_REFUSED_SYNC) {
        mini_printf("REFUSED sync frame\r\n");
    }
    if (events & SECOC_EV_REFUSED_GROUP) {
        mini_printf("REFUSED vehicle frames, a frame on the bus is not"
                    " the engine's, shown values kept\r\n");
    }
    if (events & SECOC_EV_REFUSED_STATUS) {
        mini_printf("REFUSED status frame %02x %02x %02x counter %02x\r\n",
                    secoc_refused_pdu[0], secoc_refused_pdu[1],
                    secoc_refused_pdu[2], secoc_refused_pdu[3]);
    }
    if (events & SECOC_EV_IN_STEP) {
        mini_printf("in step with the engine, trip %u count %u\r\n",
                    secoc_freshness >> 16, secoc_freshness & 0xFFFFu);
    }
}

/* Drop frames that piled up while the screen started */
static void drop_early_frames(void)
{
    bio_can_frame_t f;

    while (bio_can_get(&f)) {
    }
    bio_can_queue_lost = 0;
}

static uint32_t band_trip;
static uint32_t band_event = BAND_NONE;
static uint32_t band_event_until;
static uint32_t band_service;

/* Picks what the band at the top of the screen says. */
static void band_update(uint32_t events, uint32_t flags)
{
    uint32_t now = (uint32_t)millis();

    if (events & (SECOC_EV_REFUSED_STATUS | SECOC_EV_REFUSED_SYNC
                  | SECOC_EV_REFUSED_GROUP)) {
        band_event = BAND_REFUSED;
        band_event_until = now + REFUSED_SHOW_MS;
    }
    if (events & SECOC_EV_IN_STEP) {
        uint32_t trip = secoc_freshness >> 16;

        if (band_trip != 0u && trip != band_trip) {
            band_event = BAND_RESTARTED;
            band_event_until = now + RESTART_SHOW_MS;
        }
        band_trip = trip;
    }
    if (band_event != BAND_NONE
        && (int32_t)(now - band_event_until) >= 0) {
        band_event = BAND_NONE;
    }

    if (secoc_in_step) {
        band_service = (flags & STATUS_FLAG_SERVICE) ? 1u : 0u;
    }
    display_want.band_arg = band_trip;
    if (!keym_paired) {
        display_want.band = BAND_UNPAIRED;
        return;
    }
    if (flags & STATUS_FLAG_ENROLLED) {
        display_want.band_arg |= BAND_ARG_ENROLLED;
    }
    if (flags & STATUS_FLAG_STAGED) {
        display_want.band_arg |= BAND_ARG_STAGED;
    }
    if (band_event == BAND_REFUSED) {
        display_want.band = BAND_REFUSED;
    } else if (band_service) {
        display_want.band = BAND_SERVICE;
    } else if (!secoc_in_step) {
        display_want.band = BAND_NO_STATUS;
    } else if (flags & STATUS_FLAG_SELF_TEST) {
        display_want.band = BAND_SAFE;
        display_want.band_arg = 0x100u | get(SIG_GEAR);
    } else if (band_event == BAND_RESTARTED) {
        display_want.band = BAND_RESTARTED;
    } else {
        display_want.band = BAND_IN_STEP;
    }
}

static void screen_update(uint32_t flags)
{
    uint32_t lamps = 0;

    if (get(SIG_DOOR_OPEN_FL) || get(SIG_DOOR_OPEN_FR)
        || get(SIG_DOOR_OPEN_RR) || get(SIG_DOOR_OPEN_RL)) {
        lamps |= LAMP_DOOR;
    }
    if (get(SIG_PARKING_BRAKE)) {
        lamps |= LAMP_PARK;
    }
    if (get(SIG_SEATBELT_UNLATCHED)) {
        lamps |= LAMP_BELT;
    }
    if (get(SIG_BRAKE_PRESSED)) {
        lamps |= LAMP_BRAKE;
    }
    if (flags & STATUS_FLAG_CHECK_ENGINE) {
        lamps |= LAMP_CHECK;
    }
    display_want.speed_kmh = get(SIG_SPEED) / 100u;
    display_want.rpm = ((get(SIG_RPM) * 25u) + 16u) / 32u;
    display_want.odometer_km = get(SIG_ODOMETER);
    display_want.lamps = lamps;
}

static const char *state_text(uint32_t flags)
{
    if (!keym_paired) {
        return "NOT PAIRED";
    }
    if (band_service) {
        return "ENGINE IN SERVICE MODE";
    }
    if (!secoc_in_step) {
        return "NO STATUS";
    }
    if (flags & STATUS_FLAG_SELF_TEST) {
        return "ENGINE IN SAFE STATE";
    }
    return "in step";
}

int main(void)
{
    uint32_t flags = 0;
    uint32_t seen = 0;
    uint64_t next;
    uint64_t key_next;
    uint64_t key_first;
    uint32_t keys_seen = 0;
    uint64_t out_of_step_since = 0;

    bao_init();
    mini_printf("\r\nBao ECU cluster node\r\n");

    SecOC_Init();
    KeyM_Init();
    gpio_init(GPIO_PORT_B, FORGET_PIN);
    gpio_set_dir(GPIO_PORT_B, FORGET_PIN, false);
    gpio_pull_up(GPIO_PORT_B, FORGET_PIN);
    delay_ms(2);
    if (keym_paired && !gpio_get(GPIO_PORT_B, FORGET_PIN)) {
        KeyM_ClearPair();
    }
    mini_printf("%s\r\n", keym_paired ? "paired with an engine"
                                       : "not paired");
    Can_Init(CAN_TX_PIN, CAN_RX_PIN, CAN_BITRATE);
    irq_init();
    irq_set_handler(IRQ_TIMER0, on_tick);
    tick_start();

    display_init();
    drop_early_frames();
    next = millis();
    key_next = next;
    key_first = next + KEY_FIRST_MS;

    while (1) {
        uint32_t events;

        Can_MainFunction_Read();
        SecOC_MainFunctionRx();
        events = SecOC_TakeEvents();
        report(events);

        if (millis() >= key_next) {
            key_next += 10u;
            if (secoc_in_step || keym_keys_agreed != keys_seen) {
                keys_seen = keym_keys_agreed;
                out_of_step_since = millis();
            }
            KeyM_MainFunction(millis() >= key_first
                              && (!ecu_key_ready
                                  || millis() - out_of_step_since
                                     > KEY_STUCK_MS));
            key_report();
        }

        if (com_rx_count[PDU_ENGINE_STATUS] != seen) {
            uint32_t now = get(SIG_STATUS_FLAGS);

            seen = com_rx_count[PDU_ENGINE_STATUS];
            if ((now ^ flags) & STATUS_FLAG_CHECK_ENGINE) {
                mini_printf("status: check engine %s\r\n",
                            (now & STATUS_FLAG_CHECK_ENGINE) ? "ON" : "off");
            }
            if ((now & ~flags) & STATUS_FLAG_SERVICE) {
                mini_printf("status: engine parked and going to service"
                            " mode\r\n");
            }
            if ((now ^ flags) & (STATUS_FLAG_ENROLLED | STATUS_FLAG_STAGED)) {
                mini_printf("status: engine %s, %s\r\n",
                            (now & STATUS_FLAG_ENROLLED) ? "enrolled"
                                                         : "not enrolled",
                            (now & STATUS_FLAG_STAGED) ? "update staged"
                                                       : "no update staged");
            }
            if ((now & ~flags) & STATUS_FLAG_SELF_TEST) {
                mini_printf("status: ENGINE SELF TEST FAILED, code 0x1%02x,"
                            " engine in safe state\r\n", get(SIG_GEAR));
            }
            flags = now;
        }

        band_update(events, flags);
        screen_update(flags);
        display_step();

        if (millis() >= next) {
            uint32_t rpm = ((get(SIG_RPM) * 25u) + 16u) / 32u;

            next += 500u;
            mini_printf("%u km/h %u rpm %u km door %u brake %u"
                        " lamp %u %s | frames %u refused %u lost %u\r\n",
                        get(SIG_SPEED) / 100u, rpm, get(SIG_ODOMETER),
                        get(SIG_DOOR_OPEN_FL), get(SIG_BRAKE_PRESSED),
                        flags & 1u, state_text(flags),
                        can_rx_frames, secoc_refused, bio_can_queue_lost);
        }
    }
}
