/*
 * GNU ld script for the LPC55S69 calculator (core 0), used by the Makefile build.
 *
 * It reproduces the memory map of the MCUXpresso project (.cproject):
 *   - SRAM      : .data, .bss, an 8 KB heap after the data, a 32 KB stack at the end
 *   - CALC_RAM  : 96 KB reserved for the calculator stack (calc->ramstart/ramend)
 *   - SHMEM     : buffer shared with core 1 (graphics points)
 *   - SRAM4_PQ  : reserved for the PowerQuad (private RAM at 0xE0000000)
 * and the "global section table" that the MCUXpresso startup code expects.
 */

MEMORY
{
  PROGRAM_FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 0x90000
  SRAM (rwx)          : ORIGIN = 0x20000000, LENGTH = 0x18000
  CALC_RAM (rwx)      : ORIGIN = 0x20018000, LENGTH = 0x18000
  SRAM_CORE1 (rwx)    : ORIGIN = 0x20030000, LENGTH = 0x1800
  SHMEM (rwx)         : ORIGIN = 0x20031800, LENGTH = 0x8000
  SRAM4_PQ (rwx)      : ORIGIN = 0x20040000, LENGTH = 0x4000
  SRAMX (rwx)         : ORIGIN = 0x04000000, LENGTH = 0x8000
  USB_RAM (rwx)       : ORIGIN = 0x40100000, LENGTH = 0x4000
}

HEAP_SIZE  = 0x2000;
STACK_SIZE = 0x8000;

ENTRY(ResetISR)

SECTIONS
{
  .text : ALIGN(4)
  {
    FILL(0xff)
    __vectors_start__ = ABSOLUTE(.);
    KEEP(*(.isr_vector))

    /* Global section table, read by ResetISR to copy .data and clear .bss */
    . = ALIGN(4);
    __section_table_start = .;
    __data_section_table = .;
    LONG(LOADADDR(.data));
    LONG(    ADDR(.data));
    LONG(  SIZEOF(.data));
    __data_section_table_end = .;
    __bss_section_table = .;
    LONG(    ADDR(.bss));
    LONG(  SIZEOF(.bss));
    __bss_section_table_end = .;
    __section_table_end = .;

    *(.after_vectors*)
    *(.text*)
    *(.rodata .rodata.* .constdata .constdata.*)

    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
    PROVIDE_HIDDEN(__preinit_array_start = .);
    KEEP(*(.preinit_array))
    PROVIDE_HIDDEN(__preinit_array_end = .);
    PROVIDE_HIDDEN(__init_array_start = .);
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array))
    PROVIDE_HIDDEN(__init_array_end = .);
    PROVIDE_HIDDEN(__fini_array_start = .);
    KEEP(*(SORT(.fini_array.*)))
    KEEP(*(.fini_array))
    PROVIDE_HIDDEN(__fini_array_end = .);
    . = ALIGN(4);
  } > PROGRAM_FLASH

  .ARM.extab : ALIGN(4)
  {
    *(.ARM.extab* .gnu.linkonce.armextab.*)
  } > PROGRAM_FLASH

  .ARM.exidx : ALIGN(4)
  {
    __exidx_start = .;
    *(.ARM.exidx* .gnu.linkonce.armexidx.*)
    __exidx_end = .;
  } > PROGRAM_FLASH

  _etext = .;

  .data : ALIGN(4)
  {
    FILL(0xff)
    _data = .;
    *(vtable)
    *(.ramfunc*)
    *(.data*)
    . = ALIGN(4);
    _edata = .;
  } > SRAM AT > PROGRAM_FLASH

  .bss (NOLOAD) : ALIGN(4)
  {
    _bss = .;
    *(.bss*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    PROVIDE(end = .);
  } > SRAM

  /* Buffer shared with core 1: not initialised by the startup code */
  .noinit_shmem (NOLOAD) : ALIGN(4)
  {
    *(.noinit_shmem*)
  } > SHMEM
  PROVIDE(__start_noinit_shmem = ORIGIN(SHMEM));

  /* Heap right after the data, stack at the end of SRAM */
  _pvHeapStart = _ebss;
  _pvHeapLimit = _pvHeapStart + HEAP_SIZE;
  _vStackTop   = ORIGIN(SRAM) + LENGTH(SRAM);
  _vStackBase  = _vStackTop - STACK_SIZE;
  ASSERT(_pvHeapLimit <= _vStackBase, "SRAM overflow: data + heap collide with the stack")
}
