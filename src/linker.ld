/* ============================================================
 *  nightglean kernel - linker script
 *  Build 004: Export _kernel_end for the PMM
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

    /* 4KB-align the end so the PMM can reserve whole pages */
    . = ALIGN(4096);
    _kernel_end = .;

    /DISCARD/ : {
        *(.comment)
        *(.note*)
    }
}
