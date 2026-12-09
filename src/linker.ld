/* ============================================================
 *  nightglean kernel - linker script
 *  Build 002: Link the kernel at physical address 0x10000
 *
 *  The bootloader loads the kernel binary to 0x10000, so the
 *  linker must lay out all sections starting from that address.
 * ============================================================ */

ENTRY(_kernel_entry)

SECTIONS
{
    . = 0x10000;

    .text : {
        *(.text)
    }

    .rodata : {
        *(.rodata)
    }

    .data : {
        *(.data)
    }

    .bss : {
        *(.bss)
        *(COMMON)
    }

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }
}
