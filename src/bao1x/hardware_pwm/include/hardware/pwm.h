/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * PWM driver for the Baochip-1x, 4 slices of 4 channels
 *
 *   Slice 1  PB0 to PB3 on AF3
 *   Slice 2  PC0 to PC3 on AF3
 */

#ifndef _HARDWARE_PWM_H
#define _HARDWARE_PWM_H

#include "bao/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Set a slice's frequency. Returns the period for duty calculations. */
uint16_t pwm_init(uint slice, uint32_t freq_hz);

/* Set the duty count, 0 is always low and period is always high */
void pwm_set_duty(uint slice, uint channel, uint16_t duty);

/* Set duty as a percentage (0 to 100). */
void pwm_set_percent(uint slice, uint channel, uint32_t percent);

/* Stop a PWM slice. */
void pwm_stop(uint slice);

/* Get the period (counter top) for a running slice. */
uint16_t pwm_get_period(uint slice);

/* Set a pin up for PWM output, for example pwm_init_pin(GPIO_PORT_B, 1) */
void pwm_init_pin(uint port, uint pin);

#ifdef __cplusplus
}
#endif

#endif
