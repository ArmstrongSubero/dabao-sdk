/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bao ECU engine node
 * Sends Toyota Corolla frames at 500 kbit/s and an authenticated status
 *
 *   10 ms     WHEEL_SPEEDS 0x0AA, SPEED 0x0B4, ENGINE_RPM 0x1C4
 *   100 ms    PCM_CRUISE_2 0x1D3, ENGINE_STATUS 0x3A0,
 *             BODY_CONTROL_STATE_2 0x610
 *   500 ms    UI_SETTING 0x611, BODY_CONTROL_STATE 0x620
 *   on ask    ENGINE_SYNC 0x3A1
 *
 * Panel commands, one byte followed by its inverse
 *   0x01 to 0xB5   road speed in km/h, plus 1
 *   0xC0 to 0xCF   doors, bit 0 FL, bit 1 FR, bit 2 RR, bit 3 RL
 *   0xD0 to 0xDF   bit 0 brake, bit 1 parking brake, bit 2 seatbelt
 *                  unlatched, bit 3 check engine
 *   0xE0           back to the pot and the switches
 *   0xE1           stray read of the key vault page
 *   0xE2           overwrite the stack canary
 *   0xE3           restart through the watchdog
 *   0xE4           flip a bit in the self tests' state
 *   0xE5           service mode, parked only
 *   0xE6           pair with the cluster, parked only
 *   0xE7           forget the pairing, parked only
 *   0xF0           engine speed follows the road speed
 *
 * Panel values, check is the inverse of the XOR of the bytes before it
 *   0xF1 hi lo check        engine speed in rpm
 *   0xF2 b2 b1 b0 check     odometer in km
 *
 * Service mode runs the Bao Fleet client in place of the ECU.
 * Set it up in fleet_config.h.
 * Commands are serial, enroll CODE, check and exit.
 *
 * Wiring
 *   PB4 (BIO4) --> transceiver CTX
 *   PB5 (BIO5) <-- transceiver CRX
 *   PC9 (ADC0) <-- pot wiper, 0.3 to 1.0 V
 *   PB1        <-- door switch to ground
 *   PB2        <-- brake switch to ground
 *   PB3        <-- check engine switch to ground
 *   PB11       <-- stray read switch to ground
 *   PB12       <-- stack canary switch to ground
 *   PB13 (RX)  <-- USB serial TX, optional
 *   PB14 (TX)  --> USB serial RX, optional
 */

#include "bao.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/uart.h"
#include "hardware/wdt.h"
#include "fleet_client.h"
#include "fleet_link.h"

#if __has_include("fleet_config.h")
#include "fleet_config.h"
#define FLEET_BUILT_IN 1
#else
#define FLEET_BUILT_IN 0
#define FLEET_HOST ""
#define FLEET_PORT 0
#define FLEET_RUNNING_VERSION 1u
static const uint8_t fleet_root_ca[1] = { 0 };
static const uint8_t fleet_release_pub[32] = { 0 };
#endif

#define ECU_NODE ECU_NODE_ENGINE

#define CLASSB_FAULT_INJECTION 0
#define CLASSB_WATCHDOG_MS     250u
#define CLASSB_FLASH_CHUNK_BYTES 1024u
#include "classb.h"

#include "ComStack_Cfg.h"
#include "Can.h"
#include "CanIf.h"
#include "PduR.h"
#include "SecOC.h"
#include "Com.h"

#define KEYM_BEFORE_OP() wdt_feed()
#include "KeyM.h"

#define CAN_TX_PIN      4u
#define CAN_RX_PIN      5u
#define CAN_BITRATE     500000u

#define POT_MIN_MV      300u
#define POT_MAX_MV      1000u
#define SPEED_MAX_X100  18000u

#define BUG_PIN         11u
#define SELF_TEST_PIN   12u
#define KEY_VAULT_PAGE  0x603D9000u

#ifndef ODO_START_M
#define ODO_START_M     48213000u
#endif

#define PANEL_UART      2u
#define PANEL_PAIR_MS   100u
#define PANEL_LOCAL     0xE0u
#define PANEL_STRAY     0xE1u
#define PANEL_STACK     0xE2u
#define PANEL_RESTART   0xE3u
#define PANEL_STATE     0xE4u
#define PANEL_SERVICE   0xE5u
#define PANEL_PAIR      0xE6u
#define PANEL_FORGET    0xE7u

#define SERVICE_REQ_BASE   0x603C9000u
#define SERVICE_REQ_MAGIC  0x31565253u
#define SERVICE_BAUD       115200u
#define SERVICE_POLL_MS    200u
#define SERVICE_IDLE_MS    30000u
#define SERVICE_LEAVE_MS   350u
#define FLEET_CERT_MAGIC   0x31434642u
#define FLEET_STAGED_MAGIC 0x31534642u
#define PANEL_RPM_AUTO  0xF0u
#define PANEL_RPM       0xF1u
#define PANEL_ODOMETER  0xF2u
#define RPM_MAX         8000u
#define ODOMETER_MAX_KM 999999u

#define BODY_BRAKE      0x01u
#define BODY_PARKING    0x02u
#define BODY_SEATBELT   0x04u
#define BODY_CHECK      0x08u

static uint32_t panel_active;
static uint32_t panel_kmh;
static uint32_t panel_doors;
static uint32_t panel_body;
static uint32_t panel_action;
static uint32_t panel_rpm_set;
static uint32_t panel_rpm;
static uint8_t panel_frame[5];
static uint32_t panel_frame_have;
static uint32_t panel_frame_need;
static uint32_t odo_m = ODO_START_M;
static uint32_t odo_mm;
static uint32_t panel_first;
static uint32_t panel_first_at;
static uint32_t panel_have_first;

static void panel_apply(uint32_t b)
{
    if (b >= 0x01u && b <= 0xB5u) {
        panel_kmh = b - 1u;
        panel_active = 1;
    } else if ((b & 0xF0u) == 0xC0u) {
        panel_doors = b & 0x0Fu;
        panel_active = 1;
    } else if ((b & 0xF0u) == 0xD0u) {
        panel_body = b & 0x0Fu;
        panel_active = 1;
    } else if (b == PANEL_LOCAL) {
        panel_active = 0;
        panel_rpm_set = 0;
    } else if (b == PANEL_RPM_AUTO) {
        panel_rpm_set = 0;
    } else if (b >= PANEL_STRAY && b <= PANEL_FORGET) {
        panel_action = b;
    }
}

static void panel_frame_done(void)
{
    uint32_t check = 0;
    uint32_t value = 0;
    uint32_t i;

    for (i = 0; i + 1u < panel_frame_need; i++) {
        check ^= panel_frame[i];
    }
    if (panel_frame[panel_frame_need - 1u] != (check ^ 0xFFu)) {
        return;
    }
    for (i = 1; i + 1u < panel_frame_need; i++) {
        value = (value << 8) | panel_frame[i];
    }
    if (panel_frame[0] == PANEL_RPM && value <= RPM_MAX) {
        panel_rpm = value;
        panel_rpm_set = 1;
    }
    if (panel_frame[0] == PANEL_ODOMETER && value <= ODOMETER_MAX_KM) {
        odo_m = value * 1000u;
        odo_mm = 0;
    }
}

static void panel_poll(void)
{
    while (uart_is_readable(PANEL_UART)) {
        uint32_t b = (uint8_t)uart_getc(PANEL_UART);
        uint32_t now = (uint32_t)millis();
        uint32_t in_time = now - panel_first_at <= PANEL_PAIR_MS;

        if (panel_frame_have && !in_time) {
            panel_frame_have = 0;
        }
        if (panel_frame_have) {
            panel_frame[panel_frame_have++] = (uint8_t)b;
            panel_first_at = now;
            if (panel_frame_have == panel_frame_need) {
                panel_frame_done();
                panel_frame_have = 0;
            }
        } else if (panel_have_first
            && in_time
            && b == (panel_first ^ 0xFFu)) {
            panel_apply(panel_first);
            panel_have_first = 0;
        } else if (b == PANEL_RPM || b == PANEL_ODOMETER) {
            panel_frame[0] = (uint8_t)b;
            panel_frame_have = 1;
            panel_frame_need = (b == PANEL_RPM) ? 4u : 5u;
            panel_first_at = now;
            panel_have_first = 0;
        } else {
            panel_first = b;
            panel_first_at = now;
            panel_have_first = 1;
        }
    }
}

static void restart(void)
{
    mini_printf("panel: restart\r\n");
    while (1) {
        (void)millis();
    }
}

static int low(uint32_t pin)
{
    return !gpio_get(GPIO_PORT_B, pin);
}

static uint32_t speed_from_pot(uint32_t mv)
{
    if (mv <= POT_MIN_MV) {
        return 0;
    }
    if (mv >= POT_MAX_MV) {
        return SPEED_MAX_X100;
    }
    return ((mv - POT_MIN_MV) * SPEED_MAX_X100) / (POT_MAX_MV - POT_MIN_MV);
}

static void set(uint8_t signal, uint32_t value)
{
    Com_SendSignal(signal, &value);
}

static void wait_until(uint32_t when)
{
    while ((int32_t)((uint32_t)millis() - when) < 0) {
        panel_poll();
        Can_MainFunction_Read();
    }
}

static void stray_read(void)
{
    uint32_t value;

    mini_printf("bug: reading the key vault page\r\n");
    value = *(volatile uint32_t *)KEY_VAULT_PAGE;
    mini_printf("bug: the read went through, 0x%08x\r\n", value);
}

/* Damage the canary and let the self tests find it */
static void damage_stack_canary(void)
{
    volatile uint32_t *canary = (volatile uint32_t *)_main_stack_bottom;

    mini_printf("damage: stack canary overwritten\r\n");
    canary[0] = 0u;
}

static void damage_test_state(void)
{
    volatile uint32_t *copy = (volatile uint32_t *)&classb_s_inv;

    mini_printf("damage: one bit of the self test state flipped\r\n");
    copy[1] ^= 1u;
}

static uint32_t stored_word(uint32_t address)
{
    uint32_t value;

    rram_read(address, (uint8_t *)&value, sizeof(value));
    return value;
}

/* What the fleet client has stored, for the status PDU. */
static uint32_t fleet_flags(void)
{
    uint32_t flags = 0;

    if (stored_word(FLEET_STATE_BASE) == FLEET_CERT_MAGIC) {
        flags |= STATUS_FLAG_ENROLLED;
    }
    if (stored_word(FLEET_STATE_BASE + 0x1000u) == FLEET_STAGED_MAGIC
        && stored_word(FLEET_STATE_BASE + 0x1004u) > FLEET_RUNNING_VERSION) {
        flags |= STATUS_FLAG_STAGED;
    }
    return flags;
}

static uint32_t service_requested(void)
{
    uint32_t none = 0;

    if (stored_word(SERVICE_REQ_BASE) != SERVICE_REQ_MAGIC) {
        return 0;
    }
    rram_write(SERVICE_REQ_BASE, (const uint8_t *)&none, sizeof(none));
    return 1;
}

static void service_restart(void)
{
    wdt_start(100u);
    while (1) {
        (void)millis();
    }
}

static const fleet_config_t fleet_cfg = {
    FLEET_HOST,
    FLEET_PORT,
    fleet_root_ca,
    sizeof(fleet_root_ca),
    fleet_release_pub,
    FLEET_RUNNING_VERSION,
};

static uint32_t service_command(const char *line)
{
    char serial[17];
    fleet_result_t res;
    int rc;

    if (line[0] == 's') {
        if (fleet_identity(serial) == FLEET_OK) {
            mini_printf("serial %s, %s\r\n", serial,
                        fleet_enrolled() ? "enrolled" : "not enrolled");
        }
        return 0;
    }
    if (line[0] == 'e' && line[1] == 'n' && line[6] == ' ') {
        rc = fleet_enroll(line + 7);
        mini_printf("enroll %d: %s\r\n", rc, fleet_last_error());
        return 0;
    }
    if (line[0] == 'c') {
        rc = fleet_check("service", &res);
        mini_printf("check %d: offered %u, staged %u, heartbeat %d, %s\r\n",
                    rc, (unsigned)res.offered, (unsigned)res.staged,
                    res.heartbeat, fleet_last_error());
        return 0;
    }
    if (line[0] == 'e' && line[1] == 'x') {
        return 1;
    }
    mini_printf("commands: serial, enroll CODE, check, exit\r\n");
    return 0;
}

/* The fleet client, in place of the ECU. Ends in a restart. */
static void service_run(void)
{
    char serial[17];
    char line[48];
    char in[32];
    uint32_t len = 0;
    uint32_t leave = 0;
    uint64_t last_heard = millis();
    int rc;

    gpio_init(GPIO_PORT_B, CAN_TX_PIN);
    gpio_set_dir(GPIO_PORT_B, CAN_TX_PIN, true);
    gpio_put(GPIO_PORT_B, CAN_TX_PIN, true);
    rc = fleet_init(&fleet_cfg);
    uart_init(PANEL_UART, SERVICE_BAUD);
    mini_printf("\r\nBao ECU engine node, service mode, release %u\r\n",
                (unsigned)FLEET_RUNNING_VERSION);
    if (!FLEET_BUILT_IN) {
        mini_printf("service: this build has no fleet\r\n");
        leave = 1;
    } else if (rc != FLEET_OK) {
        mini_printf("service: init %d: %s\r\n", rc, fleet_last_error());
        leave = 1;
    } else if (fleet_identity(serial) != FLEET_OK) {
        mini_printf("service: identity: %s\r\n", fleet_last_error());
        leave = 1;
    } else {
        mini_printf("serial %s, %s\r\n", serial,
                    fleet_enrolled() ? "enrolled" : "not enrolled");
    }

    while (!leave) {
        int n = fleet_link_input(in, sizeof(in));
        int i;

        if (n >= 0) {
            last_heard = millis();
        }
        for (i = 0; i < n && !leave; i++) {
            char c = in[i];

            if (c == '\r' || c == '\n') {
                if (len) {
                    line[len] = 0;
                    leave = service_command(line);
                    len = 0;
                    last_heard = millis();
                }
            } else if (len + 1u < sizeof(line)) {
                line[len++] = c;
            }
        }
        if (millis() - last_heard > SERVICE_IDLE_MS) {
            mini_printf("service: no bridge\r\n");
            leave = 1;
        }
        delay_ms(SERVICE_POLL_MS);
    }
    mini_printf("service: done, restarting as the ECU\r\n");
    service_restart();
}

/* Leaves the bus for service mode. Taken only when parked. */
static void service_enter(uint32_t kmh_x100, uint32_t body, uint32_t flags)
{
    uint32_t magic = SERVICE_REQ_MAGIC;
    uint32_t next = (uint32_t)millis();
    uint32_t end = next + SERVICE_LEAVE_MS;
    PduIdType id;

    if (kmh_x100 != 0u || !(body & BODY_PARKING)) {
        mini_printf("service: refused, the car is not parked\r\n");
        return;
    }
    mini_printf("service: parked, leaving the bus\r\n");
    for (id = 0; id < COM_PDU_COUNT; id++) {
        if (id != PDU_ENGINE_STATUS) {
            Com_StopPdu(id);
        }
    }
    SecOC_StopGroup();
    set(SIG_STATUS_FLAGS, flags | STATUS_FLAG_SERVICE);

    while ((int32_t)(next - end) < 0) {
        Com_MainFunctionTx();
        Can_MainFunction_Read();
        SecOC_MainFunctionTx();
        wdt_feed();
        next += COM_TICK_MS;
        wait_until(next);
    }
    rram_write(SERVICE_REQ_BASE, (const uint8_t *)&magic, sizeof(magic));
    while (1) {
        (void)millis();
    }
}

static void key_report(void)
{
    uint32_t events = KeyM_TakeEvents();

    if (events & KEYM_EV_UNPAIRED) {
        mini_printf("key: pairing forgotten\r\n");
    }
    if (events & KEYM_EV_PAIRED) {
        mini_printf("key: paired with the cluster\r\n");
    }
    if (events & KEYM_EV_KEY) {
        mini_printf("key: agreed with the cluster, number %u\r\n",
                    keym_keys_agreed);
    }
    if (events & KEYM_EV_BAD_SIGNATURE) {
        mini_printf("key: REFUSED, signature is not the paired"
                    " cluster's\r\n");
    }
    if (events & KEYM_EV_HW) {
        mini_printf("key: exchange failed\r\n");
    }
}

/* Pairing and forgetting are taken only when parked. */
static void key_command(uint32_t action, uint32_t kmh_x100, uint32_t body)
{
    if (kmh_x100 != 0u || !(body & BODY_PARKING)) {
        mini_printf("key: refused, the car is not parked\r\n");
        return;
    }
    if (action == PANEL_PAIR) {
        mini_printf("key: pairing, sending the public key\r\n");
        KeyM_StartPairing();
    } else {
        KeyM_Forget();
    }
}

void classb_fail_safe(uint32_t code)
{
    PduIdType id;
    uint32_t next = (uint32_t)millis();

    for (id = 0; id < COM_PDU_COUNT; id++) {
        if (id != PDU_ENGINE_STATUS) {
            Com_StopPdu(id);
        }
    }
    SecOC_StopGroup();
    set(SIG_STATUS_FLAGS, STATUS_FLAG_SELF_TEST);
    set(SIG_GEAR, code & 0xFFu);
    mini_printf("SELF TEST FAILED, code 0x%x: safe state\r\n", code);

    while (1) {
        Com_MainFunctionTx();
        Can_MainFunction_Read();
        SecOC_MainFunctionTx();
        KeyM_MainFunction(!ecu_key_ready);
        key_report();
        wdt_feed();

        if (panel_action == PANEL_RESTART) {
            restart();
        }
        next += COM_TICK_MS;
        wait_until(next);
    }
}

int main(void)
{
    uint32_t tick = 0;
    uint32_t next;
    uint32_t pin;
    uint32_t bug_armed = 0;
    uint32_t self_test_armed = 0;
    uint32_t fleet;

    bao_init();
    if (service_requested()) {
        service_run();
    }
    fleet = fleet_flags();
    mini_printf("\r\nBao ECU engine node\r\n");
    mini_printf("fleet: %s, %s\r\n",
                (fleet & STATUS_FLAG_ENROLLED) ? "enrolled" : "not enrolled",
                (fleet & STATUS_FLAG_STAGED) ? "update staged"
                                             : "no update staged");

    adc_init();
    for (pin = 1; pin <= 3u; pin++) {
        gpio_init(GPIO_PORT_B, pin);
        gpio_set_dir(GPIO_PORT_B, pin, false);
        gpio_pull_up(GPIO_PORT_B, pin);
    }
    gpio_init(GPIO_PORT_B, BUG_PIN);
    gpio_set_dir(GPIO_PORT_B, BUG_PIN, false);
    gpio_pull_up(GPIO_PORT_B, BUG_PIN);
    gpio_init(GPIO_PORT_B, SELF_TEST_PIN);
    gpio_set_dir(GPIO_PORT_B, SELF_TEST_PIN, false);
    gpio_pull_up(GPIO_PORT_B, SELF_TEST_PIN);
    Can_Init(CAN_TX_PIN, CAN_RX_PIN, CAN_BITRATE);
    SecOC_Init();
    KeyM_Init();
    mini_printf("trip %u, %s\r\n", secoc_freshness >> 16,
                keym_paired ? "paired" : "not paired");

    set(SIG_ENGINE_RUNNING, 1);
    set(SIG_DASH_UNITS, 1);
    set(SIG_COOLANT, 90u + 40u);
    set(SIG_GEAR, 4);

    classb_startup();
    mini_printf("self tests passed, image crc 0x%08x\r\n", classb_image_crc);
    next = (uint32_t)millis();

    while (1) {
        uint32_t mv = adc_raw_to_mv(adc_read_raw(0));
        uint32_t kmh_x100 = speed_from_pot(mv);
        uint32_t doors = low(1) ? 1u : 0u;
        uint32_t body = (low(2) ? BODY_BRAKE : 0u)
                        | (low(3) ? BODY_CHECK : 0u);
        uint32_t action = panel_action;
        uint32_t rpm;

        panel_action = 0;
        if (panel_active) {
            kmh_x100 = panel_kmh * 100u;
            doors = panel_doors;
            body = panel_body;
        }
        rpm = 800u + (kmh_x100 * 35u) / 100u;
        if (panel_rpm_set) {
            rpm = panel_rpm;
        }
        uint32_t wheel = kmh_x100 + 6767u;

        set(SIG_WHEEL_SPEED_FR, wheel);
        set(SIG_WHEEL_SPEED_FL, wheel);
        set(SIG_WHEEL_SPEED_RR, wheel);
        set(SIG_WHEEL_SPEED_RL, wheel);
        set(SIG_SPEED, kmh_x100);
        set(SIG_RPM, (rpm * 32u) / 25u);
        set(SIG_ENGINE_RUNNING, rpm ? 1u : 0u);
        set(SIG_DASH_SPEED, kmh_x100 / 100u);
        set(SIG_ODOMETER, odo_m / 1000u);

        set(SIG_DOOR_OPEN_FL, doors & 1u);
        set(SIG_DOOR_OPEN_FR, (doors >> 1) & 1u);
        set(SIG_DOOR_OPEN_RR, (doors >> 2) & 1u);
        set(SIG_DOOR_OPEN_RL, (doors >> 3) & 1u);
        set(SIG_BRAKE_PRESSED, (body & BODY_BRAKE) ? 1u : 0u);
        set(SIG_PARKING_BRAKE, (body & BODY_PARKING) ? 1u : 0u);
        set(SIG_SEATBELT_UNLATCHED, (body & BODY_SEATBELT) ? 1u : 0u);
        uint32_t flags = fleet
                         | ((body & BODY_CHECK) ? STATUS_FLAG_CHECK_ENGINE
                                                : 0u);

        set(SIG_STATUS_FLAGS, flags);

        Com_MainFunctionTx();
        Can_MainFunction_Read();
        SecOC_MainFunctionTx();

        if (!low(SELF_TEST_PIN)) {
            self_test_armed = 1;
        } else if (self_test_armed) {
            damage_stack_canary();
            self_test_armed = 0;
        }
        if (action == PANEL_STACK) {
            damage_stack_canary();
        }
        if (action == PANEL_STATE) {
            damage_test_state();
        }
        classb_run();

        if (!low(BUG_PIN)) {
            bug_armed = 1;
        } else if (bug_armed) {
            stray_read();
            bug_armed = 0;
        }
        if (action == PANEL_STRAY) {
            stray_read();
        }
        if (action == PANEL_RESTART) {
            restart();
        }
        if (action == PANEL_SERVICE) {
            service_enter(kmh_x100, body, flags);
        }
        if (action == PANEL_PAIR || action == PANEL_FORGET) {
            key_command(action, kmh_x100, body);
        }
        KeyM_MainFunction(!ecu_key_ready);
        key_report();

        if (tick % 50u == 8u) {
            mini_printf("%u km/h %u rpm, sent %u, failed %u,"
                        " sent again %u, arbitration lost %u, %s\r\n",
                        kmh_x100 / 100u, rpm, can_tx_frames, can_tx_failed,
                        bio_can_retries, bio_can_arb_lost,
                        !keym_paired ? "not paired"
                        : ecu_key_ready ? "key agreed" : "no key yet");
        }

        odo_mm += kmh_x100 / 36u;
        odo_m += odo_mm / 1000u;
        odo_mm %= 1000u;
        tick++;

        next += COM_TICK_MS;
        wait_until(next);
    }
}
