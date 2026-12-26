# MMU sandbox, key vault and Bao Fleet client

Armstrong Subero

## MMU sandbox

Put an empty file named bao_mmu in the example folder, or set BAO_MMU=1 for one build. The program then runs in supervisor mode with a page table of its own, and boot0, boot1, the counters and the boot chain registers are not in it. Touching them stops the program with a page fault, and so does a stack that runs past its end.

```
MMU: store page fault at 0x61000fd0, pc 0x60065912, supervisor mode
MMU: below the main stack, stack overflow
MMU: halted
```

The SDK drivers, interrupts and timers work as before. Drivers that need closed registers run in machine mode behind an ecall.

Limits

- rram_write only reaches storage, from 0x60160000 up.
- The machine mode CSRs, the mailbox and the MDMA are out of reach. Use sstatus and sie in place of mstatus and mie.
- The PKE helpers that take SCE register pointers do not work.
- An image is about 23 KB bigger, and the bottom 132 KB of SRAM is taken.
- FreeRTOS and TinyUSB do not build with it.

## Key vault

Add a file named bao_keyvault beside bao_mmu. The board then has a P-256 key in the last page of storage that the program can use but not read.

- keyvault_status
- keyvault_generate, once, from the TRNG
- keyvault_public_key
- keyvault_sign_hash
- keyvault_destroy

main gets a 64 KB stack in this build. Code in machine mode can still read the key, so keep it small and ship signed firmware. The keyvault example shows it working.

## Bao Fleet client

Add a file named bao_fleet as well. This builds src/fleet with mbedTLS, and the board can enroll with a Bao Fleet server, check for a signed release, download it into a staging slot and send heartbeats over mutual TLS.

The Dabao has no network, so a bridge on UART2 opens the connection for it. It only sees TLS records. Use an ESP32-C3, or this script with baoemu:

```
python tools/fleet_bridge_emu.py build/fleet_client.elf --rram board.bin
```

The fleet_client example is the demo. Its fleet_config.h comes from tools/device_config.py in the server's folder.
