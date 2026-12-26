/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * rtos_config.h: FreeRTOS settings for rtos_usb_cdc
 * The tick hook catches USB events that raise no interrupt.
 */

#define configUSE_TICK_HOOK    1
