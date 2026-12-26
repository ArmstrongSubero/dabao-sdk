# Assertion Handling

The SDK validates parameters at runtime. Pass an out-of-range port number, a null pointer, or an invalid instance index and the chip halts immediately. This is intentional. It catches bugs at the point of the mistake instead of letting corrupted state propagate through your system.

## What triggers an assertion

```c
gpio_init(7, 0);            /* port 7 does not exist */
aes_encrypt(NULL, out, 16); /* null pointer */
spi_init(5);                /* only instances 0-3 exist */
wdt_start(0);               /* timeout must be > 0 */
```

## What you see

The program stops and UART2 prints one line:

```
[SEVS-ASSERT] src/bao1x/hardware_gpio/gpio.c:88: in gpio_init: (port < GPIO_NUM_PORTS)
```

It names the file and line, the function, and the check that failed. Interrupts are turned off before it prints. After that the chip stays in a loop inside `sevs_target_halt()`, so blinking LEDs freeze. There is no automatic reset.

Call `bao_init()` before anything else. It sets up UART2, and the message cannot be read without it.

## Printing the message your own way

Override `sevs_target_uart_write_str()` in your program, for example to put the message on a display as well. This is a weak symbol defined in the SDK. Your version replaces it at link time.

```c
#include "hardware/uart.h"

void sevs_target_uart_write_str(const char *s)
{
    while (*s) {
        uart_putc(2, *s++);
    }
}
```

Put this anywhere in your .c file, outside of main.

## Changing halt behavior

Override `sevs_target_halt()` if you want a watchdog reset instead of a spin loop:

```c
#include "hardware/wdt.h"

void sevs_target_halt(void)
{
    wdt_start_raw(1);  /* immediate reset */
    for (;;) { }
}
```
