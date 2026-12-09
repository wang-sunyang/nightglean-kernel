; ============================================================
;  nightglean kernel - 32-bit entry point
;  Build 002: Protected Mode kernel entry
;
;  Entered by far jump 0x08:0x10000 from the bootloader.
;  Sets up segment registers and stack, then calls kernel_main().
; ============================================================

bits 32
section .text
global _kernel_entry
extern kernel_main

_kernel_entry:
    ; 数据段选择子 = 0x10 (GDT 中的 data descriptor)
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax

    ; 设置栈：从 0x90000 向下增长
    ; 0x90000 在内核 (0x10000) 之上，且远低于 VGA 显存 (0xB8000)
    mov esp, 0x90000

    ; 调用 C 内核主体
    call kernel_main

    ; 如果 kernel_main 返回了，就挂起
.hang:
    hlt
    jmp .hang
