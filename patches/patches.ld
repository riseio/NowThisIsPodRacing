MEMORY {
    patch_ram : ORIGIN = 0x80801000, LENGTH = 0x7FF000
    patch_rom : ORIGIN = 0, LENGTH = 0x7FF000
}

SECTIONS {
    .ctors : { *(.ctors*) *(.init_array*) } >patch_ram AT >patch_rom
    .dtors : { *(.dtors*) } >patch_ram AT >patch_rom
    .text : { *(.text*) } >patch_ram AT >patch_rom
    .recomp_patch : { *(.recomp_patch*) *(.recomp_force_patch*) } >patch_ram AT >patch_rom
    .recomp_export : { *(.recomp_export*) } >patch_ram AT >patch_rom
    .recomp_event : { *(.recomp_event*) } >patch_ram AT >patch_rom
    .rodata : { *(.rodata*) } >patch_ram AT >patch_rom
    .data : { *(.data*) *(.got*) } >patch_ram AT >patch_rom
    .bss (NOLOAD) : { *(.bss*) *(COMMON) } >patch_ram
    ASSERT(. <= 0x81000000, "Patch data exceeds runtime patch memory")
    .reloc 0 : { *(.reloc*) }
    .symtab 0 : { *(.symtab) }
    .strtab 0 : { *(.strtab) }
    .shstrtab 0 : { *(.shstrtab) }
    /DISCARD/ : { *(*) }
}
