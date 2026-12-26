/*
 * bao1x.ld
 * Linker script for bare metal programs on the Baochip-1x
 *
 *   0x60000000  boot0            128 KB   do not touch
 *   0x60020000  boot1            256 KB   do not touch
 *   0x60060000  program          1 MB     this image
 *   0x60160000  runtime storage           rram_write()
 *   0x603DA000  one way counters          never write, bricks the board
 *   0x603E0000  data slots                never write
 *   0x61000000  SRAM             2 MB     .data, .bss, stacks
 *   0x50000000  IFRAM0           128 KB   DMA buffers, top 4 KB reserved
 *   0x50020000  IFRAM1           128 KB   DMA buffers
 *
 * The first 768 bytes of the image hold the signature.
 * 0x60060300 jumps to _start at 0x60060400, so old and new boot1 both work.
 */

ENTRY(_start)

MEMORY
{
    /* Signature block. Populated by the signing tool, not by the linker. */
    SIGBLOCK (r)  : ORIGIN = 0x60060000, LENGTH = 0x300

    /* Program: 0x60060300 through 0x60160000. */
    RRAM (rx)     : ORIGIN = 0x60060300, LENGTH = 0xFFD00

    SRAM (rwx)    : ORIGIN = 0x61000000, LENGTH = 0x200000

    /* Leave the top 4 KB alone, boot1's UART buffer is at 0x5001F000 */
    IFRAM0 (rw)   : ORIGIN = 0x50000000, LENGTH = 0x1F000

    IFRAM1 (rw)   : ORIGIN = 0x50020000, LENGTH = 0x20000
}

/* Region bounds, referenced by the checks at the end of this file. */
_program_start   = 0x60060000;
_program_end     = 0x60160000;
_boot1_start     = 0x60020000;

/* Trap stack at the top of SRAM, main stack right below it */
_trap_stack_size = 0x800;
_stack_size      = 0x2000;
_stack_top       = ORIGIN(SRAM) + LENGTH(SRAM);
_trap_stack_top  = _stack_top;
_main_stack_top  = _trap_stack_top - _trap_stack_size;
_stack_limit     = _main_stack_top - _stack_size;

/* Crash record for the assertion handler, survives a soft reset */
_sevs_crash_size  = 0x100;
_sevs_crash_start = _stack_limit - _sevs_crash_size;

SECTIONS
{
    /* Fixed start, so a table with a large alignment cannot move the program. */
    .text ORIGIN(RRAM) :
    {
        KEEP(*(.text.entry))
        . = 0x100;
        KEEP(*(.text.start))
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.srodata .srodata.*)
        *(.gnu.linkonce.r.*)
        . = ALIGN(4);
    } > RRAM

    .preinit_array : ALIGN(4)
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } > RRAM

    .init_array : ALIGN(4)
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > RRAM

    .fini_array : ALIGN(4)
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array*))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > RRAM

    /* Page tables that protect the RRAM. See crt0.S. */
    .sram_guard : ALIGN(4096)
    {
        KEEP(*(.sram_guard))
    } > RRAM

    /* Entries that point at the other two tables, the assembler cannot shift */
    _regs_guard_pte = (ABSOLUTE(_regs_guard) >> 2) | 1;
    _rram_guard_pte = (ABSOLUTE(_rram_guard) >> 2) | 1;

    .data : ALIGN(4)
    {
        _data_start = .;
        *(.data .data.*)
        *(.sdata .sdata.*)
        . = ALIGN(4);
        _data_end = .;
    } > SRAM AT > RRAM

    _data_lma   = LOADADDR(.data);
    _image_end  = _data_lma + (_data_end - _data_start);
    _image_size = _image_end - _program_start;

    .bss (NOLOAD) : ALIGN(4)
    {
        _bss_start = .;
        *(.bss .bss.*)
        *(.sbss .sbss.*)
        *(COMMON)
        . = ALIGN(4);
        _bss_end = .;
    } > SRAM

    /* Fixed address, so a .bss that is too big fails at link time */
    .sevs_crash _sevs_crash_start (NOLOAD) :
    {
        KEEP(*(.sevs_crash))
        . = _sevs_crash_size;
    } > SRAM

    /* Reserve the stack where it actually sits */
    .stack _stack_limit (NOLOAD) :
    {
        _stack_bottom = .;
        . = . + _stack_size + _trap_stack_size;
    } > SRAM

    .dma_buffers (NOLOAD) : ALIGN(4)
    {
        _dma_start = .;
        *(.dma_buffers .dma_buffers.*)
        . = ALIGN(4);
        _dma_end = .;
    } > IFRAM0

    __global_pointer$ = _data_start + 0x800;

    /DISCARD/ :
    {
        *(.comment)
        *(.note.*)
        *(.eh_frame*)
    }

    /* Build checks. A project that trips one of these does not link. */

    ASSERT(_image_end <= _program_end,
        "Program too large: the image runs past 0x60160000 into runtime storage. Maximum program size is 1,047,808 bytes. Move large constant data (model weights, lookup tables, audio) into runtime storage with rram_write() and read it with rram_read() instead of compiling it into the image.")

    ASSERT(ADDR(.text) >= _program_start,
        "Code is placed below 0x60060000, which is the boot0 and boot1 region. The program must start at 0x60060300.")

    ASSERT(_data_lma >= _program_start,
        "Initialised data is placed below 0x60060000, which is the boot0 and boot1 region.")

    ASSERT(_bss_end <= _sevs_crash_start,
        "Out of SRAM: .bss reaches the crash record and stack at the top of memory. Reduce static and global data, or move large buffers into runtime storage.")

    ASSERT(_stack_limit + _stack_size + _trap_stack_size == _stack_top,
        "Stack reservation does not reach the top of SRAM. This file and crt0.S disagree about where the stacks live.")

    ASSERT(((_sram_guard | _regs_guard | _rram_guard) & 0xFFF) == 0,
        "A page table in crt0.S is not on a 4 KB boundary.")

    ASSERT(_trap_stack_size >= 0x400,
        "Trap stack too small: the handler frame is 144 bytes and sevs_assert_fail needs 320 on top. Keep _trap_stack_size at 0x400 or more.")

    ASSERT(_dma_end <= ORIGIN(IFRAM0) + LENGTH(IFRAM0),
        "Too many DMA buffers: .dma_buffers reaches 0x5001F000, which is the boot chain's UART transmit buffer. Overwriting it kills the serial console.")
}
