#ifndef _BAO_RESET_H
#define _BAO_RESET_H

#include "bao/platform.h"

/* Reset the chip and boot again from boot0, does not return */

#ifdef BAO_MMU

/* Same reset through the machine mode service */
void bao_mmu_software_reset(void);

static inline void bao_software_reset(void)
{
    bao_mmu_software_reset();
    while (1) { }
}

#else

void bao_software_reset(void);

#endif

#endif
