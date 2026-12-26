# FreeRTOS on the Baochip-1x

Armstrong Subero

FreeRTOS V11.3.3 for the Dabao. The kernel and the RISC-V port are the stock sources. The Baochip parts are portable/port_bao1x.c and portable/freertos_risc_v_chip_specific_extensions.h.

Tested on the Dabao and on baoemu.

## Building

Put an empty file named bao_rtos in the example folder and build as usual. BAO_RTOS=1 in the environment does the same for one build.

```
bao_flash build rtos_hello
bao_flash run COM24 rtos_hello
```

An example folder can also hold

- rtos_config.h, to change settings from FreeRTOSConfig.h
- bao_tinyusb, to add TinyUSB
- tusb_config.h, the TinyUSB settings

On baoemu use --keep-going, since the port yields with ecall.

```
baoemu --keep-going --ms 2500 build/rtos_hello.elf
```

## Writing a program

- Call bao_init, create the tasks, then call vTaskStartScheduler.
- Do not call irq_init. It turns interrupts on before the scheduler is ready.
- Register interrupt handlers with irq_set_handler as usual. The FromISR calls and portYIELD_FROM_ISR work in them. Interrupts do not nest.
- delay_ms blocks the task and lets others run. delay_us still spins.
- mini_printf is locked, so lines from two tasks stay whole. Other drivers need a mutex if two tasks share them.
- Timer0 is free for your program. It stops while the core sleeps.

## Settings

The tick is 1000 Hz from the TickTimer, and configTICK_RATE_HZ has to divide 1000. The heap is heap_4 with 64 KB.

Static allocation, queue sets, run time stats, the hooks and tickless idle are off by default. An rtos example shows each of them with its own rtos_config.h.

## Faults

An exception prints TRAP with mcause, mepc, mtval and the task name, then halts. A failed configASSERT prints the file and line. A stack that leaves SRAM prints STACK OVERFLOW and halts before anything is stored outside SRAM.

## Tests

rtos_suite runs 16 of the tests in one program and ends with SUITE: 16 tests, 0 failed. It takes about 50 seconds.

```
bao_flash run COM24 rtos_suite
```

To run them all on baoemu:

```
python3 third_party/freertos/tests/run_rtos.py -Og -Os -O2
```

rtos_drivers needs an MPU6050 on PB11 and PB12 and a jumper from PC1 to PC2. The second half of rtos_tickless needs falling edges on PB4.

## Limits

- The MMU sandbox does not work with FreeRTOS.
- vTaskListTasks and vTaskGetRunTimeStatistics need snprintf, which the SDK does not have.
- Waking early from tickless idle has only been run on baoemu.
