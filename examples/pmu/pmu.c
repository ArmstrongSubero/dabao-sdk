/*
 * pmu.c
 * Print the clock tree
 * Uses SDK constants and the UART2 divider. Do not read the CGU or PMU
 * registers from a program, a read in that region can brick the board.
 *
 * Wiring
 *   PB14 --> USB-serial RX
 */

#include "bao.h"



int main(void)
{
    bao_init();

    mini_printf("\r\nClock Summary\r\n\r\n");

    mini_printf("Clocks set by boot0/boot1 (SDK constants):\r\n");
    mini_printf("  ACLK:   %u Hz (CPU, Timer0, TickTimer)\r\n", ACLK_HZ);
    mini_printf("  FCLK:   %u Hz (BIO)\r\n", FCLK_HZ);
    mini_printf("  PCLK:   %u Hz (PWM reference, ACLK / 8)\r\n", ACLK_HZ / 8);
    mini_printf("  perclk: %u Hz (UART, SPI, I2C; measured from UART2 setup)\r\n",
                uart_get_perclk());
    mini_printf("  cycle counter: %u cycles per us (measured)\r\n", cycles_per_us());
    mini_printf("\r\n");

    mini_printf("The CGU, PMU, AON, RTC, WDT and ATIMER registers are not read\r\n");
    mini_printf("here. They share the boot chain register region and even a\r\n");
    mini_printf("read there can permanently damage the board.\r\n");

    while (1) {
        __asm__ volatile ("wfi");
    }
}
