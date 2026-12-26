# Dabao SDK

Armstrong Subero

The Dabao SDK is a set of headers, drivers and build scripts for writing programs in C on the Baochip-1x, a RISC-V chip, using the Dabao board. 

The API will feel familiar if you have used the Raspberry Pi Pico SDK. Programs are bare metal by default, start at main, and run one at a time. FreeRTOS is included, and the Zephyr port uses the same drivers.

## Requirements

- Python 3
- pyserial and pure25519, installed with pip
- The xPack RISC-V compiler, riscv-none-elf-gcc 15.2.0, from https://github.com/xpack-dev-tools/riscv-none-elf-gcc-xpack/releases
- A USB serial adapter at 115200 baud on PB14 (TX) and PB13 (RX) to see printed output

Extract the compiler into the SDK folder, so that xpack-riscv-none-elf-gcc-15.2.0-1 sits beside bao_flash.bat. The build script finds it there. It also works from your PATH.

## Build and flash

Press RESET on the board first, so it is waiting for a program.

Windows:

```
bao_flash build blink
bao_flash flash COM9 blink
```

Linux and macOS:

```
chmod +x bao_flash.sh
./bao_flash.sh build blink
./bao_flash.sh flash /dev/ttyACM0 blink
```

The run command builds and flashes in one step, and list shows every example.

```
bao_flash run COM9 blink
bao_flash list
```

After a normal flash, RESET takes the board back to the boot1 prompt, ready for the next program. Add --persistent to make the program start by itself after every reset and power up:

```
bao_flash flash COM9 blink --persistent
```

To get back to boot1 from a persistent program, hold PROG, tap RESET, wait a second and release PROG.

If your serial adapter has DTR wired to the RUN pin (pin 30), it can reset the board for you:

```
bao_flash flash COM9 blink --icsp COM4
```

## Flashing without the SDK

If you only want to flash a UF2 file, such as a MicroPython build, uv can run the flashing tool straight from GitHub (https://docs.astral.sh/uv/). Press RESET first here as well.

```
uvx --refresh --from git+https://github.com/ArmstrongSubero/dabao-sdk dabao-serial-flash --persistent <PORT> <uf2_file>
```

## Your own program

Make a folder in examples with one .c file in it, then build it by the folder name.

```c
#include "bao.h"

int main(void)
{
    bao_init();
    mini_printf("Hello!\r\n");

    gpio_init(GPIO_PORT_B, 1);
    gpio_set_dir(GPIO_PORT_B, 1, true);

    while (1) {
        gpio_toggle(GPIO_PORT_B, 1);
        delay_ms(500);
    }
}
```

## Drivers

Headers are in hardware/, for example hardware/i2c.h.

- gpio, uart, spi, i2c, pwm, adc: the everyday peripherals. UART, SPI and I2C have blocking and async calls.
- timer, irq, rtc, wdt, power, reset: timing, interrupts, watchdog and power down
- rram: storage on the chip that keeps its contents without power
- qspi, w25q: external flash
- aes, sha, trng, pke, alu, sign: the crypto engines, with ECDSA and Ed25519 signatures
- bio, bio_dma: the four BIO cores and memory copies with them
- bio_usbh, bio_i2s, bio_can: a USB host, audio out and CAN on the BIO cores
- st7796: a 480 by 320 display
- classb.h: self tests for safety work

SD cards go over SPI with FatFS, and TinyUSB gives the board a USB serial port. The hello_uart, i2c_mpu6050, fatfs and usb_cdc examples are good places to start.

## FreeRTOS

Put an empty file named bao_rtos in your example folder and it builds with FreeRTOS. Add a file named bao_tinyusb for USB serial as well, and rtos_config.h to change the FreeRTOS settings. The rtos_hello and rtos_usb_cdc examples show both.

The port is described in third_party/freertos/FREERTOS_BAO1X_PORT.md.

## Zephyr

The Zephyr port is a project of its own at https://github.com/ArmstrongSubero/baochip-zephyr. It carries copies of the SDK's crypto, BIO, flash and storage drivers. After changing a driver here, this lists the copies that are out of date, and --copy updates them:

```
python tools/sync_zephyr.py ../Dabao-Zephyr
python tools/sync_zephyr.py ../Dabao-Zephyr --copy
```

GPIO, UART, SPI, I2C, ADC, PWM and USB have native Zephyr drivers in the port.

## BIO programs in C and Python

tools/bioc builds programs for the BIO cores from C, assembly or Python. Its own README covers how to use it, with examples in tools/bioc/examples. Copy one of those folders into examples to build it with bao_flash.

```
python tools/bioc/bioc.py tools/bioc/examples/serial/main.c
```

## Protection of the boot chain

One store to a one way counter at the top of the RRAM can brick the board, and so can a read of the RRAM controller. The startup code uses the MMU to shut your program out of these places, for reads as well as writes:

- boot0 and boot1
- the one way counters and key slots, from 0x603DA000 up
- the RRAM controller at 0x40000000
- the boot chain registers, 0x40040000 to 0x4007FFFF
- the empty space on both sides of SRAM

The rest of the RRAM can be read but not written. A stray pointer or a stack that runs away stops with a fault instead of getting through. This is always on. Write to the RRAM with rram_write, which only accepts the program and storage areas.

The guard_check example shows the block working on your board. It closes a page of its own SRAM and tries a load and a store there, so it never touches the regions above.

A full sandbox is also available, where your program cannot reach the boot chain at all. Put an empty file named bao_mmu in the example folder to use it. docs/MMU_SANDBOX.md covers the sandbox, the key vault and the Bao Fleet client. FreeRTOS and TinyUSB do not build with the sandbox.

## Pins

The header pinout is in docs/Dabao_Pinout.png.

- LED: PB1 on pin 29 in the examples
- UART2: PB14 TX on pin 15, PB13 RX on pin 16
- I2C0: PB11 SCL on pin 27, PB12 SDA on pin 26
- SPI2: PC0 clock on pin 14, PC1 MOSI on pin 12, PC2 MISO on pin 11, PC3 chip select on pin 10
- ADC: PC9 on pin 6
- PWM: PB1, PB2 and PB3 on pins 29, 31 and 32, and PC0 to PC3
- QSPI1: PC7 to PC13 on pins 8, 7, 6, 5, 4, 2 and 1

## Limits

- One I2C, SPI or UART transfer at a time on an instance. I2C transfers go up to 4096 bytes.
- The I2C driver has one set of buffers, so use one I2C instance at a time.
- The peripheral clock is 99 MHz and not 100, because the PLL's fractional divider does not work.
- The chip's SDIO block has faults, so use SPI for SD cards.
- The MDMA block cannot be used from bare metal. Use BIO DMA.
- Programs can be up to 1,047,808 bytes. Storage for your data runs from 0x60160000 to 0x603DA000. Never write above that.

## Credits

The Baochip-1x and the Dabao board are by bunnie Huang and the Baochip project. 

The USB device driver under TinyUSB comes from the MicroPython contributors. FreeRTOS, FatFS, TinyUSB and mbedTLS are in third_party under their own licenses.

For the register level detail behind the SDK and if you want to support my work, see The Dabao Book now in its Second Edition at https://payhip.com/b/EwSZv.

## License

Apache 2.0
