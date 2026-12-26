/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Run C functions on the BIO cores from an ordinary program
 * bio_run(function, core, arguments) starts one. bioc.py builds them into
 * bio_cores.h.
 */

#ifndef BIORUN_H
#define BIORUN_H

#include <stdint.h>

#define BIO_FCLK_HZ    700000000u
#define BIO_US(n)      ((n) * 700u)
#define BIO_MS(n)      ((n) * 700000u)

#define BIO_USUAL_OUT_FIFO(core) (((core) + 2u) & 3u)
#define BIO_DONE_EVENT(core) (1u << (20u + (core)))

#ifdef BIO_CORE_BUILD

#include "biocore.h"

#ifndef BIO_CORE_NUMBER
#define BIO_CORE_NUMBER 0
#endif

/* bioc moves put() to another FIFO when two cores would share one */
#ifndef BIO_PUT_FIFO
#define BIO_PUT_FIFO BIO_USUAL_OUT_FIFO(BIO_CORE_NUMBER)
#endif

#define BIO_OUT_FIFO(core) BIO_USUAL_OUT_FIFO(core)

/* Time */

BIO_INLINE void tick(void)
{
    wait_quantum();
}

BIO_INLINE uint32_t mark(void)
{
    return BIO_GET("x31");
}

BIO_INLINE uint32_t since(uint32_t start)
{
    return ((BIO_GET("x31") - start) << 2) >> 2;
}

BIO_INLINE void until(uint32_t start, uint32_t clocks)
{
    wait_clock(start + clocks);
}

BIO_INLINE void wait_clocks(uint32_t clocks)
{
    wait_clock(BIO_GET("x31") + clocks);
}

/* Pins */

BIO_INLINE void drive(uint32_t pin, uint32_t level)
{
    uint32_t bit = 1u << pin;

    pins_mask(bit);
    pins_write(level ? bit : 0u);
    pins_output(bit);
}

BIO_INLINE void release(uint32_t pin)
{
    uint32_t bit = 1u << pin;

    pins_mask(bit);
    pins_input(bit);
}

BIO_INLINE uint32_t sample(uint32_t pin)
{
    return (pins_read() >> pin) & 1u;
}

BIO_INLINE void wait_high(uint32_t pin)
{
    while (!sample(pin)) {
    }
}

BIO_INLINE void wait_low(uint32_t pin)
{
    while (sample(pin)) {
    }
}

BIO_INLINE void wait_rise(uint32_t pin)
{
    wait_low(pin);
    wait_high(pin);
}

BIO_INLINE void wait_fall(uint32_t pin)
{
    wait_high(pin);
    wait_low(pin);
}

BIO_INLINE void pulse(uint32_t pin, uint32_t clocks)
{
    uint32_t start = mark();

    drive(pin, 1);
    until(start, clocks);
    drive(pin, 0);
}

BIO_INLINE uint32_t width(uint32_t pin, uint32_t level)
{
    uint32_t start;

    while (sample(pin) == level) {
    }

    while (sample(pin) != level) {
    }

    start = mark();

    while (sample(pin) == level) {
    }

    return since(start);
}

/* Words to and from the main CPU, and signals between cores */

BIO_INLINE uint32_t get(void)
{
    return fifo_read(BIO_CORE_NUMBER);
}

BIO_INLINE void put(uint32_t value)
{
    fifo_write(BIO_PUT_FIFO, value);
    event_set(BIO_DONE_EVENT(BIO_CORE_NUMBER));
}

BIO_INLINE void notify(uint32_t signal)
{
    event_set(1u << signal);
}

BIO_INLINE void wait_for(uint32_t signal)
{
    event_mask(1u << signal);
    (void)event_read();
    event_clear(1u << signal);
    event_mask(0);
}

BIO_INLINE void send(int fifo, uint32_t value)  { fifo_write(fifo, value); }
BIO_INLINE uint32_t receive(int fifo)           { return fifo_read(fifo); }

/* The simple calls */

BIO_INLINE void high(uint32_t pin)     { drive(pin, 1); }
BIO_INLINE void low(uint32_t pin)      { drive(pin, 0); }
BIO_INLINE void toggle(uint32_t pin)   { drive(pin, !sample(pin)); }

BIO_INLINE uint32_t input(uint32_t pin)
{
    release(pin);

    return sample(pin);
}

__attribute__((noinline, unused)) static void bio_wait(uint32_t count,
                                                       uint32_t step)
{
    uint32_t when = BIO_GET("x31");

    while (count--) {
        when += step;
        wait_clock(when);
    }
}

BIO_INLINE void pause(uint32_t ms)     { bio_wait(ms, BIO_MS(1)); }
BIO_INLINE void pause_us(uint32_t us)  { bio_wait(us, BIO_US(1)); }

#else

#include "hardware/bio.h"
#include "hardware/irq.h"

#define BIO_SHARED(type, name)

#include "bio_cores.h"

/* FIFOs the main CPU reads, set by bio_cores.h when bioc moved one */
#ifdef BIO_OUT_FIFOS
#define BIO_OUT_FIFO(core) ((BIO_OUT_FIFOS >> (4u * ((core) & 3u))) & 3u)
#else
#define BIO_OUT_FIFO(core) BIO_USUAL_OUT_FIFO(core)
#endif

/* BIO_MAIN_ONLY leaves these names out of the main CPU build */

#ifndef BIO_MAIN_ONLY

static inline void tick(void)                          { }
static inline uint32_t mark(void)                      { return 0; }
static inline uint32_t since(uint32_t s)               { (void)s; return 0; }
static inline void until(uint32_t s, uint32_t c)       { (void)s; (void)c; }
static inline void wait_clocks(uint32_t c)             { (void)c; }
static inline void drive(uint32_t p, uint32_t l)       { (void)p; (void)l; }
static inline void release(uint32_t p)                 { (void)p; }
static inline uint32_t sample(uint32_t p)              { (void)p; return 0; }
static inline void wait_high(uint32_t p)               { (void)p; }
static inline void wait_low(uint32_t p)                { (void)p; }
static inline void wait_rise(uint32_t p)               { (void)p; }
static inline void wait_fall(uint32_t p)               { (void)p; }
static inline void pulse(uint32_t p, uint32_t c)       { (void)p; (void)c; }
static inline uint32_t width(uint32_t p, uint32_t l)   { (void)p; (void)l; return 0; }
static inline uint32_t get(void)                       { return 0; }
static inline void put(uint32_t v)                     { (void)v; }
static inline void notify(uint32_t s)                  { (void)s; }
static inline void wait_for(uint32_t s)                { (void)s; }
static inline void send(int f, uint32_t v)             { (void)f; (void)v; }
static inline uint32_t receive(int f)                  { (void)f; return 0; }
static inline void high(uint32_t p)                    { (void)p; }
static inline void low(uint32_t p)                     { (void)p; }
static inline void toggle(uint32_t p)                  { (void)p; }
static inline uint32_t input(uint32_t p)               { (void)p; return 0; }
static inline void pause(uint32_t ms)                  { (void)ms; }
static inline void pause_us(uint32_t us)               { (void)us; }
static inline void wait_quantum(void)                  { }
static inline void wait_clock(uint32_t t)              { (void)t; }
static inline uint32_t clock_count(void)               { return 0; }
static inline uint32_t core_id(void)                   { return 0; }
static inline uint32_t pins_read(void)                 { return 0; }
static inline void pins_write(uint32_t v)              { (void)v; }
static inline void pins_high(uint32_t v)               { (void)v; }
static inline void pins_low(uint32_t v)                { (void)v; }
static inline void pins_output(uint32_t v)             { (void)v; }
static inline void pins_input(uint32_t v)              { (void)v; }
static inline void pins_mask(uint32_t v)               { (void)v; }
static inline void event_mask(uint32_t v)              { (void)v; }
static inline void event_set(uint32_t v)               { (void)v; }
static inline void event_clear(uint32_t v)             { (void)v; }
static inline uint32_t event_read(void)                { return 0; }
static inline void fifo_write(int f, uint32_t v)       { (void)f; (void)v; }
static inline uint32_t fifo_read(int f)                { (void)f; return 0; }

#endif

#define BIO_RUN_ARGS 7u

struct bio_run_slot {
    const uint32_t *words;
    uint32_t count;
    uint32_t pins;
    uint32_t arg_pins;
    uint32_t hz;
    uint32_t nargs;
    uint32_t args[BIO_RUN_ARGS];
};

static struct bio_run_slot bio_run_slots[4];
static void (*bio_run_handlers[4])(uint32_t value);
static uint32_t bio_run_cores;
static uint32_t bio_run_ready;
static uint32_t bio_run_irq_ready;
static uint32_t bio_run_extra_pins;

static inline void bio_run_setup(void)
{
    if (bio_run_ready) {
        return;
    }

    bio_init(FCLK_HZ);
    bio_run_ready = 1;

#ifdef BIO_HAS_SHARED
    bio_allow_range(0, (uint32_t)(uintptr_t)&bio_shared_block,
                    sizeof(bio_shared_block));
#endif
}

/* A word to a core, waiting for room. */

static inline void bio_put(uint32_t core, uint32_t value)
{
    while (bio_fifo_level(core) >= BIO_FIFO_DEPTH) {
    }

    bio_fifo_push(core, value);
}

static inline uint32_t bio_has(uint32_t core)
{
    return bio_fifo_level(BIO_OUT_FIFO(core)) != 0u;
}

/* A word from a core, waiting for one. */

static inline uint32_t bio_get(uint32_t core)
{
    while (!bio_has(core)) {
    }

    return bio_fifo_pop(BIO_OUT_FIFO(core));
}

static inline void bio_run_restart(void)
{
    uint32_t core;
    uint32_t i;

    bio_stop_all();
    bio_map_pins_mask(bio_run_extra_pins);

    for (core = 0; core < 4u; core++) {
        struct bio_run_slot *slot = &bio_run_slots[core];
        uint32_t pins = slot->pins;

        if (!(bio_run_cores & (1u << core))) {
            continue;
        }

        for (i = 0; i < slot->nargs; i++) {
            if (slot->arg_pins & (1u << i)) {
                pins |= 1u << (slot->args[i] & 31u);
            }
        }

        bio_load_code_words(core, slot->words, slot->count);
        bio_map_pins_mask(pins);

        if (slot->hz) {
            bio_set_target_freq(core, slot->hz);
        }
    }

    BIO_SFR_FIFO_CLR = 0xF;
    bio_event_clear(0xF00000u);
    bio_start_cores(bio_run_cores);

    for (core = 0; core < 4u; core++) {
        struct bio_run_slot *slot = &bio_run_slots[core];

        if (!(bio_run_cores & (1u << core))) {
            continue;
        }

#ifdef BIO_HAS_SHARED
        bio_put(core, (uint32_t)(uintptr_t)&bio_shared_block);
#endif

        for (i = 0; i < slot->nargs; i++) {
            bio_put(core, slot->args[i]);
        }
    }
}

static inline void bio_run_program(uint32_t core, const uint32_t *words,
                                   uint32_t count, uint32_t pins,
                                   uint32_t arg_pins, uint32_t hz,
                                   const uint32_t *args, uint32_t nargs)
{
    struct bio_run_slot *slot = &bio_run_slots[core & 3u];
    uint32_t i;

    bio_run_setup();

    slot->words = words;
    slot->count = count;
    slot->pins = pins;
    slot->arg_pins = arg_pins;
    slot->hz = hz;
    slot->nargs = nargs > BIO_RUN_ARGS ? BIO_RUN_ARGS : nargs;

    for (i = 0; i < slot->nargs; i++) {
        slot->args[i] = args[i];
    }

    bio_run_cores |= 1u << (core & 3u);
    bio_run_restart();
}

static inline void bio_stop(uint32_t core)
{
    bio_run_cores &= ~(1u << core);
    bio_stop_cores(1u << core);
}

/* Hands pins to the BIO that the tool could not see in the source. */

static inline void bio_pins(uint32_t mask)
{
    bio_run_setup();
    bio_run_extra_pins |= mask;
    bio_map_pins_mask(mask);
}

static void bio_run_irq(uint32_t pending)
{
    uint32_t core;

    (void)pending;

    for (core = 0; core < 4u; core++) {
        if (!bio_run_handlers[core]) {
            continue;
        }

        if (!(bio_event_status() & BIO_DONE_EVENT(core))) {
            continue;
        }

        bio_event_clear(BIO_DONE_EVENT(core));

        while (bio_has(core)) {
            bio_run_handlers[core](bio_fifo_pop(BIO_OUT_FIFO(core)));
        }
    }
}

/* Calls the handler from an interrupt with each word the core puts. */

static inline void bio_on_result(uint32_t core, void (*handler)(uint32_t))
{
    bio_run_setup();
    bio_run_handlers[core & 3u] = handler;
    BIO_SFR_IRQMASK_0 |= BIO_DONE_EVENT(core & 3u);

    if (!bio_run_irq_ready) {
        bio_run_irq_ready = 1;
        irq_init();
        irq_set_handler(IRQ_ARRAY10, bio_run_irq);
        irq_enable_events(IRQ_ARRAY10, 1u << 3);
    }
}

#define BIO_RUN_LIST(...)  ((const uint32_t[]){ 0u, ##__VA_ARGS__ })
#define BIO_RUN_COUNT(...) (sizeof(BIO_RUN_LIST(__VA_ARGS__)) / 4u - 1u)

#define bio_run_every(function, core, hz, ...) \
    bio_run_program(core, bio_##function##_c##core, \
                    sizeof(bio_##function##_c##core) / 4u, \
                    bio_##function##_c##core##_pins, \
                    bio_##function##_c##core##_arg_pins, (hz), \
                    BIO_RUN_LIST(__VA_ARGS__) + 1, \
                    BIO_RUN_COUNT(__VA_ARGS__))

#define bio_run(function, core, ...) \
    bio_run_every(function, core, 0u, ##__VA_ARGS__)

#endif

#endif
