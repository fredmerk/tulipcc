/* SPDX-License-Identifier: MIT */
ENTRY(modula_instrument_v1)
PHDRS { code PT_LOAD FLAGS(5); }
SECTIONS
{
    . = 0;
    .modula : ALIGN(4) {
        *(.literal .literal.*)
        KEEP(*(.text.modula_entry))
        *(.text .text.*)
        . = ALIGN(4);
    } :code
    .unsupported : { *(.rodata .rodata.* .data .data.* .bss .bss.* COMMON) }
    ASSERT(SIZEOF(.unsupported) == 0, "v1 feasibility image requires host-owned data")
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) }
}
