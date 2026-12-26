/*
 * mlkem_all.c  ML-KEM-512, 768 and 1024 in one compilation unit
 *
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Includes mlkem_native.c once for each parameter set, the way the
 * monolithic_build_multilevel example of mlkem-native does. The code that
 * does not depend on the parameter set is compiled with the first one
 * only. The program has to define ROVARI_PQ_ALL_SETS before this file,
 * and gets rovari_mlkem512_*, rovari_mlkem768_* and rovari_mlkem1024_*.
 */

#define MLK_CONFIG_MULTILEVEL_WITH_SHARED
#define MLK_CONFIG_MONOBUILD_KEEP_SHARED_HEADERS
#define MLK_CONFIG_PARAMETER_SET 512
#include "mlkem_native.c"
#undef MLK_CONFIG_PARAMETER_SET
#undef MLK_CONFIG_MULTILEVEL_WITH_SHARED

#define MLK_CONFIG_MULTILEVEL_NO_SHARED
#define MLK_CONFIG_PARAMETER_SET 768
#include "mlkem_native.c"
#undef MLK_CONFIG_PARAMETER_SET
#undef MLK_CONFIG_MONOBUILD_KEEP_SHARED_HEADERS

#define MLK_CONFIG_PARAMETER_SET 1024
#include "mlkem_native.c"
#undef MLK_CONFIG_PARAMETER_SET
#undef MLK_CONFIG_MULTILEVEL_NO_SHARED
