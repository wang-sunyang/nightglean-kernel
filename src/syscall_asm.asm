; ============================================================
;  nightglean kernel - System call assembly layer
;  Build 007: Ring 3 user mode
; ============================================================

bits 32
section .text

extern syscall_dispatch
extern kernel_resume_after_user ; C: dispatch next process / start multitasking
global switch_to_user
global syscall_stub
global user_program

; ------------------------------------------------------------
;  void switch_to_user(unsigned int user_eip, unsigned int user_esp);
;  Uses IRET to drop from ring 0 into ring 3 by crafting a stack frame.
;  args: [ebp+8]=user_eip, [ebp+12]=user_esp
; ------------------------------------------------------------
switch_to_user:
    push ebp
    mov ebp, esp
    mov eax, [ebp + 8]              ; user_eip
    mov ecx, [ebp + 12]             ; user_esp

    sub esp, 20                     ; build IRET frame (5 dwords)
    mov [esp + 0],  eax             ; EIP    = user entry
    mov dword [esp + 4],  0x1B      ; CS     = user code (RPL 3)
    ; EFLAGS = 0x2 (IF=0): interrupts stay OFF during the ring3 demo,
    ; because the PIC is remapped only later in sched_init().  With IF=1
    ; the timer IRQ would hit default vector 8 (#DF) -> triple fault.
    mov dword [esp + 8],  0x002     ; EFLAGS = IF clear
    mov [esp + 12], ecx             ; ESP    = user stack
    mov dword [esp + 16], 0x23      ; SS     = user data (RPL 3)
    iret                            ; -> ring 3 (never returns here normally)

; ------------------------------------------------------------
;  int 0x80 syscall handler (entered from ring 3).
;  CPU already switched to kernel stack via TSS.esp0 and pushed:
;    [esp+0] user EIP, [esp+4] user CS, [esp+8] EFLAGS,
;    [esp+12] user ESP, [esp+16] user SS
; ------------------------------------------------------------
syscall_stub:
    pushad
    mov ebp, esp                    ; ebp -> pushad frame (points at EDI!)
    ; pushad pushes in order EAX,ECX,EDX,EBX,ESP,EBP,ESI,EDI,
    ; so after pushad the stack (low->high) is:
    ;   [ebp+0]=EDI [ebp+4]=ESI [ebp+8]=EBP [ebp+12]=ESP(dummy)
    ;   [ebp+16]=EBX [ebp+20]=EDX [ebp+24]=ECX [ebp+28]=EAX
    ;   [ebp+32]=user EIP [ebp+36]=user CS [ebp+40]=EFLAGS ...
    mov esi, [ebp + 28]             ; esi = syscall number = EAX

    cmp esi, 2                      ; SYS_EXIT ?
    je .do_exit

    ; cdecl: dispatch(num, a, b, c) — push right to left
    push dword [ebp + 20]           ; c = EDX
    push dword [ebp + 24]           ; b = ECX
    push dword [ebp + 16]           ; a = EBX
    push dword [ebp + 28]           ; num = EAX
    call syscall_dispatch
    add esp, 16
    mov [ebp + 28], eax             ; return value -> user EAX after popad

    ; --- normal return to ring 3 ---
    popad
    iret                            ; back to ring 3

.do_exit:
    ; We are already in ring 0 (CPL=0) inside the syscall handler.
    ; Restore a clean kernel stack and hand control back to the kernel,
    ; which decides whether to launch the next process or start tasks.
    mov esp, 0x90000                          ; clean kernel stack top
    jmp kernel_resume_after_user

; ------------------------------------------------------------
;  user_program - the actual ring 3 demo, written in assembly.
;  It only asks the kernel for services via int 0x80.
; ------------------------------------------------------------
user_program:
    ; --- Read MY process's private data page at virtual 0x40000 ---
    ; Each process has its own CR3, so this SAME virtual address resolves
    ; to a different physical page ('A' for proc0, 'B' for proc1).
    mov al, [0x40000]               ; al = 'A' or 'B' depending on CR3
    mov [msg_proc], al              ; patch char into byte 0 of our message

    ; --- sys_print(msg) via int 0x80 ---
    mov eax, 0                      ; SYS_PRINT
    mov ebx, msg_proc
    mov ecx, msg_proc_len
    int 0x80

    ; --- sys_exit(0) -> back to kernel (kernel resumes next process) ---
    mov eax, 2                      ; SYS_EXIT
    xor ebx, ebx
    int 0x80

    hlt                             ; never reached

section .rodata
; Byte 0 is overwritten at runtime with this process's private-page char.
msg_proc:    db "? : my private page @0x40000 (independent CR3 space)", 0
msg_proc_len: equ 52

