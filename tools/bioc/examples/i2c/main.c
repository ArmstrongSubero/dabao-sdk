/*
 * main.c: an I2C master written out in C on one BIO core
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * 100 kHz, data on PB2 and clock on PB3, both pulled up. A line is
 * pulled low with drive and let go with release, never driven high.
 *
 * Core 1 plays a small device at address 0x48 with four registers on
 * PB4 and PB5. Wire PB2 to PB4 and PB3 to PB5 to try the bus with no
 * part. The device needs its own pins because all four cores share
 * one output enable per pin. 
 *
 */

#include "bao.h"
#include "hardware/gpio.h"
#include "biorun.h"

#define SDA_PIN    2
#define SCL_PIN    3
#define DEV_SDA    4
#define DEV_SCL    5
#define BUS_HZ     100000u
#define DEVICE     0x48u
#define NOBODY     0x20u
#define READ       0x80000000u
#define NACK       0x100u

void i2c(uint32_t sda, uint32_t scl);
void i2c_device(uint32_t sda, uint32_t scl);

static uint32_t i2c_write(uint32_t address, uint32_t reg, uint32_t value)
{
    bio_put(0, (address << 16) | (reg << 8) | value);

    return bio_get(0);
}

static uint32_t i2c_read(uint32_t address, uint32_t reg)
{
    bio_put(0, READ | (address << 16) | (reg << 8));

    return bio_get(0);
}

int main(void)
{
    uint32_t good = 0;
    uint32_t a;
    uint32_t b;
    uint32_t c;
    uint32_t d;

    bao_init();

    gpio_pull_up(GPIO_PORT_B, SDA_PIN);
    gpio_pull_up(GPIO_PORT_B, SCL_PIN);
    gpio_pull_up(GPIO_PORT_B, DEV_SDA);
    gpio_pull_up(GPIO_PORT_B, DEV_SCL);

    bio_run_every(i2c, 0, 4u * BUS_HZ, SDA_PIN, SCL_PIN);
    bio_run(i2c_device, 1, DEV_SDA, DEV_SCL);
    delay_us(100);

    a = i2c_read(DEVICE, 0);
    b = i2c_write(DEVICE, 2, 0x5A);
    c = i2c_read(DEVICE, 2);
    d = i2c_write(NOBODY, 0, 0);

    mini_printf("register 0 reads 0x%02x\r\n", a);
    mini_printf("write gives 0x%x, register 2 reads 0x%02x\r\n", b, c);
    mini_printf("write to an empty address gives 0x%x\r\n", d);

    good += a == 0x11u;
    good += b == 0u;
    good += c == 0x5Au;
    good += d == NACK;

    mini_printf("i2c: %u of 4\r\n", good);

    while (1) {
    }
}

/* The master. Each tick is a quarter of a bit. */

static void i2c_start(uint32_t sda, uint32_t scl)
{
    release(sda);
    tick();

    release(scl);
    tick();

    drive(sda, 0);
    tick();

    drive(scl, 0);
    tick();
}

static void i2c_stop(uint32_t sda, uint32_t scl)
{
    drive(sda, 0);
    tick();

    release(scl);
    tick();

    release(sda);
    tick();
}

static uint32_t i2c_bit(uint32_t sda, uint32_t scl, uint32_t out)
{
    uint32_t in;

    if (out) {
        release(sda);
    } else {
        drive(sda, 0);
    }

    tick();
    release(scl);
    tick();

    in = sample(sda);
    tick();

    drive(scl, 0);
    tick();

    return in;
}

static uint32_t i2c_send(uint32_t sda, uint32_t scl, uint32_t byte)
{
    uint32_t i;

    for (i = 0; i < 8u; i++) {
        i2c_bit(sda, scl, (byte >> 7) & 1u);
        byte <<= 1;
    }

    return i2c_bit(sda, scl, 1);
}

static uint32_t i2c_receive(uint32_t sda, uint32_t scl, uint32_t last)
{
    uint32_t byte = 0;
    uint32_t i;

    for (i = 0; i < 8u; i++) {
        byte = (byte << 1) | i2c_bit(sda, scl, 1);
    }

    i2c_bit(sda, scl, last);

    return byte;
}

void i2c(uint32_t sda, uint32_t scl)
{
    release(sda);
    release(scl);

    while (1) {
        uint32_t job = get();
        uint32_t address = (job >> 16) & 0x7Fu;
        uint32_t reg = (job >> 8) & 0xFFu;
        uint32_t refused;
        uint32_t answer;

        i2c_start(sda, scl);
        refused = i2c_send(sda, scl, address << 1);
        refused |= i2c_send(sda, scl, reg);

        if (job & READ) {
            i2c_start(sda, scl);
            refused |= i2c_send(sda, scl, (address << 1) | 1u);
            answer = i2c_receive(sda, scl, 1);
        } else {
            refused |= i2c_send(sda, scl, job & 0xFFu);
            answer = 0;
        }

        i2c_stop(sda, scl);
        put(refused ? NACK : answer);
    }
}

/* The device. It watches the two lines and answers at its address. */

#define DEV_START  0x100u
#define DEV_STOP   0x200u

static uint32_t dev_bit(uint32_t sda, uint32_t scl)
{
    uint32_t bit;

    wait_high(scl);
    bit = sample(sda);

    while (sample(scl)) {
        if (sample(sda) != bit) {
            return bit ? DEV_START : DEV_STOP;
        }
    }

    return bit;
}

static uint32_t dev_byte(uint32_t sda, uint32_t scl)
{
    uint32_t byte = 0;
    uint32_t i;

    for (i = 0; i < 8u; i++) {
        uint32_t bit = dev_bit(sda, scl);

        if (bit > 1u) {
            return bit;
        }

        byte = (byte << 1) | bit;
    }

    return byte;
}

static void dev_out(uint32_t sda, uint32_t scl, uint32_t bit)
{
    if (bit) {
        release(sda);
    } else {
        drive(sda, 0);
    }

    wait_high(scl);
    wait_low(scl);
    release(sda);
}

void i2c_device(uint32_t sda, uint32_t scl)
{
    uint32_t regs[4];
    uint32_t pointer = 0;
    uint32_t byte = DEV_STOP;

    regs[0] = 0x11;
    regs[1] = 0x22;
    regs[2] = 0x33;
    regs[3] = 0x44;

    release(sda);
    release(scl);

    while (1) {
        uint32_t first = 1;
        uint32_t i;

        while (byte != DEV_START) {
            byte = dev_bit(sda, scl);
        }

        wait_low(scl);
        byte = dev_byte(sda, scl);

        if (byte > 0xFFu || (byte >> 1) != DEVICE) {
            continue;
        }

        dev_out(sda, scl, 0);

        if (byte & 1u) {
            uint32_t value = regs[pointer & 3u];

            for (i = 0; i < 8u; i++) {
                dev_out(sda, scl, (value >> 7) & 1u);
                value <<= 1;
            }

            byte = DEV_STOP;
            continue;
        }

        while (1) {
            byte = dev_byte(sda, scl);

            if (byte > 0xFFu) {
                break;
            }

            if (first) {
                pointer = byte;
                first = 0;
            } else {
                regs[pointer & 3u] = byte;
                pointer++;
            }

            dev_out(sda, scl, 0);
        }
    }
}
