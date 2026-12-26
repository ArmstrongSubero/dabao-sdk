/*
 * Copyright (c) 2026 Armstrong Subero
 * SPDX-License-Identifier: Apache-2.0
 *
 * Startup and trap entry for the Baochip-1x
 *
 * Interrupts are masked first, boot1 can leave events pending.
 * Traps run on their own stack.
 *
 * The page tables close the regions in bao/bao_forbidden.h and the space
 * around SRAM, and make the RRAM read only. One bad store or read there can
 * brick the board. The core has no PMP, so mstatus.MPRV sends loads and
 * stores through the MMU. Code that writes mstatus must keep MPRV and MPP.
 *
 * Trap frame, 36 words
 *   slot  0       ra
 *   slot  1       original sp
 *   slots 2..30   x3..x31
 *   slot 31       mepc
 *   slot 32       mstatus
 *   slots 33..35  padding
 */

#define FRAME_WORDS 36
#define FRAME_BYTES (FRAME_WORDS * 4)

#define MSTATUS_MPP   0x1800
#define MSTATUS_MPRV  0x20000
#define SATP_SV32     0x80000000

/*
 * Valid, read, write, execute, user, accessed, dirty.
 * The user bit lets a program drop to user mode without its own table.
 */
#define PTE_OPEN      0xDF

/* The same without write */
#define PTE_READ      0xDB

    .section .text.entry, "ax"
    .global _entry
    .type _entry, @function
_entry:
    j       _start

    .section .text.start
    .global _start
    .type _start, @function

_start:
    csrci   mstatus, 0x8
    csrw    mie, zero
    csrw    0xBC0, zero

    .option push
    .option norelax
    la      gp, __global_pointer$
    .option pop

    la      sp, _main_stack_top

    la      t0, _trap_entry
    csrw    mtvec, t0

    la      t0, _sram_guard
    srli    t0, t0, 12
    li      t1, SATP_SV32
    or      t0, t0, t1
    csrw    satp, t0
    sfence.vma
    li      t0, MSTATUS_MPP
    csrc    mstatus, t0
    li      t0, MSTATUS_MPRV
    csrs    mstatus, t0

    la      t0, _bss_start
    la      t1, _bss_end
1:
    beq     t0, t1, 2f
    sw      zero, 0(t0)
    addi    t0, t0, 4
    j       1b
2:

    la      t0, _data_lma
    la      t1, _data_start
    la      t2, _data_end
    beq     t0, t1, 4f
3:
    beq     t1, t2, 4f
    lw      t3, 0(t0)
    sw      t3, 0(t1)
    addi    t0, t0, 4
    addi    t1, t1, 4
    j       3b
4:
    fence
    fence.i

    call    main

_hang:
    wfi
    j       _hang


    .section .text
    .align 4
    .global _trap_entry
    .type _trap_entry, @function

_trap_entry:
    csrw    mscratch, sp
    la      sp, _trap_stack_top
    addi    sp, sp, -FRAME_BYTES

    sw      x1,   0*4(sp)
    sw      x3,   2*4(sp)
    sw      x4,   3*4(sp)
    sw      x5,   4*4(sp)
    sw      x6,   5*4(sp)
    sw      x7,   6*4(sp)
    sw      x8,   7*4(sp)
    sw      x9,   8*4(sp)
    sw      x10,  9*4(sp)
    sw      x11, 10*4(sp)
    sw      x12, 11*4(sp)
    sw      x13, 12*4(sp)
    sw      x14, 13*4(sp)
    sw      x15, 14*4(sp)
    sw      x16, 15*4(sp)
    sw      x17, 16*4(sp)
    sw      x18, 17*4(sp)
    sw      x19, 18*4(sp)
    sw      x20, 19*4(sp)
    sw      x21, 20*4(sp)
    sw      x22, 21*4(sp)
    sw      x23, 22*4(sp)
    sw      x24, 23*4(sp)
    sw      x25, 24*4(sp)
    sw      x26, 25*4(sp)
    sw      x27, 26*4(sp)
    sw      x28, 27*4(sp)
    sw      x29, 28*4(sp)
    sw      x30, 29*4(sp)
    sw      x31, 30*4(sp)

    csrr    t0, mepc
    sw      t0, 31*4(sp)
    csrr    t0, mstatus
    sw      t0, 32*4(sp)
    csrr    t0, mscratch
    sw      t0,  1*4(sp)

    li      t0, MSTATUS_MPP
    csrc    mstatus, t0
    li      t0, MSTATUS_MPRV
    csrs    mstatus, t0

    call    trap_dispatch

    la      sp, _trap_stack_top
    addi    sp, sp, -FRAME_BYTES

    lw      t0, 31*4(sp)
    csrw    mepc, t0
    lw      t0, 32*4(sp)
    li      t1, MSTATUS_MPRV
    or      t0, t0, t1
    csrw    mstatus, t0

    lw      x1,   0*4(sp)
    lw      x3,   2*4(sp)
    lw      x4,   3*4(sp)
    lw      x5,   4*4(sp)
    lw      x6,   5*4(sp)
    lw      x7,   6*4(sp)
    lw      x8,   7*4(sp)
    lw      x9,   8*4(sp)
    lw      x10,  9*4(sp)
    lw      x11, 10*4(sp)
    lw      x12, 11*4(sp)
    lw      x13, 12*4(sp)
    lw      x14, 13*4(sp)
    lw      x15, 14*4(sp)
    lw      x16, 15*4(sp)
    lw      x17, 16*4(sp)
    lw      x18, 17*4(sp)
    lw      x19, 18*4(sp)
    lw      x20, 19*4(sp)
    lw      x21, 20*4(sp)
    lw      x22, 21*4(sp)
    lw      x23, 22*4(sp)
    lw      x24, 23*4(sp)
    lw      x25, 24*4(sp)
    lw      x26, 25*4(sp)
    lw      x27, 26*4(sp)
    lw      x28, 27*4(sp)
    lw      x29, 28*4(sp)
    lw      x30, 29*4(sp)
    lw      x31, 30*4(sp)

    lw      x2,   1*4(sp)

    mret


/*
 * 4 MB per entry
 *   0x100           0x40000000 to 0x403FFFFF, see _regs_guard
 *   0x180           0x60000000 to 0x603FFFFF, see _rram_guard
 *   0x181 to 0x183  0x60400000 to 0x60FFFFFF, closed
 *   0x185 to 0x1BF  0x61400000 to 0x6FFFFFFF, closed
 */
    .section .sram_guard, "a", @progbits
    .align 12
    .global _sram_guard
_sram_guard:
    .set    i, 0
    .rept   1024
    .if     (i >= 0x181) && (i <= 0x183)
    .word   0
    .elseif (i >= 0x185) && (i <= 0x1BF)
    .word   0
    .elseif i == 0x180
    .word   _rram_guard_pte
    .elseif i == 0x100
    .word   _regs_guard_pte
    .else
    .word   (i << 20) | PTE_OPEN
    .endif
    .set    i, i + 1
    .endr

/*
 * 4 KB per entry, from 0x40000000
 *   0x000 to 0x00F  RRAM controller, closed
 *   0x040 to 0x07F  boot chain registers, closed
 *   0x043 and 0x063 ATimers, open
 */
    .align 12
    .global _regs_guard
_regs_guard:
    .set    i, 0
    .rept   1024
    .if     i < 0x10
    .word   0
    .elseif (i >= 0x40) && (i < 0x80) && (i != 0x43) && (i != 0x63)
    .word   0
    .else
    .word   ((0x40000 + i) << 10) | PTE_OPEN
    .endif
    .set    i, i + 1
    .endr

/*
 * 4 KB per entry, RRAM
 *   0x000 to 0x05F  boot0 and boot1, closed
 *   0x060 to 0x3D9  program and storage, read only
 *   0x3DA to 0x3FF  counters and key slots, closed
 */
    .align 12
    .global _rram_guard
_rram_guard:
    .set    i, 0
    .rept   1024
    .if     (i >= 0x060) && (i < 0x3DA)
    .word   ((0x60000 + i) << 10) | PTE_READ
    .else
    .word   0
    .endif
    .set    i, i + 1
    .endr
