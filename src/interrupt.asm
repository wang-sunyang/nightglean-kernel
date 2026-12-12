; ============================================================
;  nightglean kernel - Interrupt & Task Switch routines
;  Build 005: Preemptive Multitasking
;
;  Design: the timer IRQ saves a full register frame on the
;  CURRENT task's kernel stack.  The C scheduler returns the
;  NEXT task's saved ESP.  Switching is then just `mov esp, eax`
;  followed by `popad` + `iret`, which resumes the new task
;  exactly where it was interrupted.
; ============================================================

bits 32
section .text

; ------------------------------------------------------------
;  void idt_flush(struct idt_ptr *p);
; ------------------------------------------------------------
global idt_flush
idt_flush:
    mov eax, [esp + 4]
    lidt [eax]
    ret

; ------------------------------------------------------------
;  void gdt_flush(struct gdtr *p);
; ------------------------------------------------------------
global gdt_flush
gdt_flush:
    mov eax, [esp + 4]
    lgdt [eax]
    ret

; ------------------------------------------------------------
;  IRQ0 (PIT timer) handler.
;
;  Stack layout on entry (CPU pushed EIP/CS/EFLAGS, then we pushad):
;    [esp+0 .. esp+28]  pushad frame: EDI ESI EBP ESP EBX EDX ECX EAX
;    [esp+32]           EIP   (cpu)
;    [esp+36]           CS
;    [esp+40]           EFLAGS
;
;  We pass the current ESP (pointing at the pushad frame) to the C
;  scheduler.  It returns the ESP of the next task to run (or 0 to
;  keep the current one).  Switching ESP + popad + iret resumes the
;  chosen task transparently.
; ------------------------------------------------------------
extern timer_isr

global irq0_stub
irq0_stub:
    pushad                          ; save EAX ECX EDX EBX ESP EBP ESI EDI

    ; NOTE: do NOT reload DS/ES here.  When preempting ring 3, IRET restores
    ; CS/SS but NOT DS/ES, so clobbering them to 0x10 would corrupt the user
    ; process's data segments on return.  Flat model means the incoming DS/ES
    ; are fine for the kernel C code too.

    ; Send EOI to master PIC BEFORE the call.  Doing it after would
    ; clobber AL (and thus EAX) which carries timer_isr's return value!
    mov al, 0x20
    out 0x20, al

    push esp                        ; arg: pointer to this task's register frame
    call timer_isr                  ; eax = next task's ESP (0 = no switch)
    add esp, 4                      ; drop argument

    test eax, eax
    jz .no_switch
    mov esp, eax                    ; switch to next task's stack
.no_switch:
    popad                           ; restore EDI..EAX (in pop order)
    iret                            ; restore EIP/CS/EFLAGS -> resume task

; ------------------------------------------------------------
;  void start_first_task(unsigned int task_esp);
;  Bootstrap the very first task: load its prepared stack frame
;  and `popad`+`iret` into its entry point.
; ------------------------------------------------------------
global start_first_task
start_first_task:
    mov eax, [esp + 4]              ; task_esp
    mov esp, eax
    popad
    iret

; ------------------------------------------------------------
;  Generic exception stub (halts) for unused IDT entries
; ------------------------------------------------------------
global exception_stub
exception_stub:
    hlt
    iret
