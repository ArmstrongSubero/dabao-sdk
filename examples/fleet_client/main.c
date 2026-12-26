/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bao Fleet client demo
 *
 *   serial         print the board's serial
 *   enroll CODE    enroll with a one time code
 *   check          check for a release and send a heartbeat
 *
 * A new release goes to the staging slot only.
 * Server settings are in fleet_config.h.
 *
 * Wiring
 *   PB14 --> bridge RX
 *   PB13 <-- bridge TX
 */

#include "bao.h"
#include "fleet_client.h"
#include "fleet_link.h"
#include "fleet_config.h"

#define CHECK_MS   60000u
#define POLL_MS    200u

static const fleet_config_t cfg = {
    FLEET_HOST,
    FLEET_PORT,
    fleet_root_ca,
    sizeof(fleet_root_ca),
    fleet_release_pub,
    FLEET_RUNNING_VERSION,
};

static void do_check(void)
{
    fleet_result_t res;
    int rc = fleet_check("ok", &res);

    mini_printf("check %d: offered %u, staged %u, heartbeat %d, %s\r\n", rc,
                (unsigned)res.offered, (unsigned)res.staged, res.heartbeat,
                fleet_last_error());
}

static void run_command(const char *line)
{
    char serial[17];

    if (line[0] == 's' && line[1] == 'e') {
        if (fleet_identity(serial) == FLEET_OK)
            mini_printf("serial %s\r\n", serial);
        return;
    }

    if (line[0] == 'e' && line[1] == 'n' && line[6] == ' ') {
        int rc = fleet_enroll(line + 7);
        mini_printf("enroll %d: %s\r\n", rc, fleet_last_error());
        return;
    }

    if (line[0] == 'c' && line[1] == 'h') {
        do_check();
        return;
    }

    mini_printf("commands: serial, enroll CODE, check\r\n");
}

int main(void)
{
    char serial[17];
    char line[48];
    uint32_t len = 0;

    bao_init();

    int rc = fleet_init(&cfg);
    mini_printf("\r\nBao Fleet client, release %u\r\n", (unsigned)FLEET_RUNNING_VERSION);
    if (rc != FLEET_OK) {
        mini_printf("init %d: %s\r\n", rc, fleet_last_error());
        for (;;) { }
    }

    if (fleet_identity(serial) != FLEET_OK) {
        mini_printf("identity: %s\r\n", fleet_last_error());
        for (;;) { }
    }
    mini_printf("serial %s, %s\r\n", serial, fleet_enrolled() ? "enrolled" : "not enrolled");

    uint64_t next_check = millis();

    for (;;) {
        char in[32];
        int n = fleet_link_input(in, sizeof(in));

        for (int i = 0; i < n; i++) {
            char c = in[i];
            if (c == '\r' || c == '\n') {
                if (len) {
                    line[len] = 0;
                    run_command(line);
                    len = 0;
                }
            } else if (len + 1 < sizeof(line)) {
                line[len++] = c;
            }
        }

        if (fleet_enrolled() && millis() >= next_check) {
            do_check();
            next_check = millis() + CHECK_MS;
        }

        delay_ms(POLL_MS);
    }
}
