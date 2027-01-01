/* SPDX-License-Identifier: MIT */
ENTRY(modula_instrument_v1)
PHDRS { code PT_LOAD FLAGS(5); ram PT_LOAD FLAGS(6); }
SECTIONS
{
    . = 0;
    .modula : ALIGN(16) {
        *(.literal .literal.*)
        KEEP(*(.text.modula_entry))
        *(.text .text.*)
        . = ALIGN(4);
    } :code
    . = 0x100000;
    .ram : ALIGN(16) {
        *(.rodata .rodata.* .data .data.*)
        . = ALIGN(16);
    } :ram
    .zero (NOLOAD) : {
        *(.bss .bss.* COMMON)
        . = ALIGN(4);
    } :ram
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
