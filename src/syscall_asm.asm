; ============================================================
;  nightglean kernel - System call assembly layer
;  Build 007: Ring 3 user mode
; ============================================================

bits 32
section .text

extern syscall_dispatch
extern kernel_boot_tasks        ; C function: start multitasking after user demo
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
    ; Simplest correct return: restore a clean kernel stack and JMP to the
    ; kernel continuation.  No IRET needed (no privilege change).
    mov esp, 0x90000                          ; clean kernel stack top
    jmp kernel_boot_tasks

; ------------------------------------------------------------
;  user_program - the actual ring 3 demo, written in assembly.
;  It only asks the kernel for services via int 0x80.
; ------------------------------------------------------------
user_program:
    ; --- TEST 1: legitimate syscall with a user-space pointer ---
    mov eax, 0                      ; SYS_PRINT
    mov ebx, msg_ring3
    mov ecx, msg_ring3_len
    int 0x80

    ; --- TEST 2: ILLEGAL syscall - pass a KERNEL address (VGA 0xB8000).
    ; The kernel's argument validator must REJECT this.  If isolation is
    ; working, EAX comes back 0xFFFFFFFE and nothing is printed from VGA.
    mov eax, 0                      ; SYS_PRINT
    mov ebx, 0xB8000                ; kernel VGA address (forbidden!)
    mov ecx, 8
    int 0x80
    cmp eax, 0xFFFFFFFE             ; did the kernel reject it?
    jne .unsafe                     ; NO -> isolation FAILED
    mov eax, 0                      ; print "kernel ptr REJECTED (isolated)"
    mov ebx, msg_rejected
    mov ecx, msg_rejected_len
    int 0x80
    jmp .done

.unsafe:
    mov eax, 0
    mov ebx, msg_unsafe
    mov ecx, msg_unsafe_len
    int 0x80

.done:
    ; --- sys_exit(0) -> back to kernel ---
    mov eax, 2                      ; SYS_EXIT
    xor ebx, ebx
    int 0x80

    hlt                             ; never reached

section .rodata
msg_ring3:   db "OK  user says: hello from RING 3 via int 0x80!", 0
msg_ring3_len: equ 46
msg_rejected: db "OK  kernel ptr 0xB8000 REJECTED - isolation WORKS!", 0
msg_rejected_len: equ 50
msg_unsafe:  db "FAIL illegal kernel pointer was accepted!", 0
msg_unsafe_len: equ 41
