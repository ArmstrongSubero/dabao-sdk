/*
 * mldsa_all.h  the public API of ML-DSA-44, 65 and 87
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Includes mldsa_native.h once for each parameter set. Goes with
 * mldsa_all.c.
 */

#ifndef ROVARI_MLDSA_ALL_H
#define ROVARI_MLDSA_ALL_H

#define MLD_CONFIG_PARAMETER_SET 44
#include "mldsa_native.h"
#undef MLD_CONFIG_PARAMETER_SET
#undef MLD_H

#define MLD_CONFIG_PARAMETER_SET 65
#include "mldsa_native.h"
#undef MLD_CONFIG_PARAMETER_SET
#undef MLD_H

#define MLD_CONFIG_PARAMETER_SET 87
#include "mldsa_native.h"
#undef MLD_CONFIG_PARAMETER_SET
#undef MLD_H

#endif
