/*
 * mlkem_all.h  the public API of ML-KEM-512, 768 and 1024
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Includes mlkem_native.h once for each parameter set. Goes with
 * mlkem_all.c.
 */

#ifndef ROVARI_MLKEM_ALL_H
#define ROVARI_MLKEM_ALL_H

#define MLK_CONFIG_PARAMETER_SET 512
#include "mlkem_native.h"
#undef MLK_CONFIG_PARAMETER_SET
#undef MLK_H

#define MLK_CONFIG_PARAMETER_SET 768
#include "mlkem_native.h"
#undef MLK_CONFIG_PARAMETER_SET
#undef MLK_H

#define MLK_CONFIG_PARAMETER_SET 1024
#include "mlkem_native.h"
#undef MLK_CONFIG_PARAMETER_SET
#undef MLK_H

#endif
