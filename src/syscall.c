/* ============================================================
 *  nightglean kernel - System call dispatcher + ring3 launcher
 *  Build 007: Ring 3 user mode
 * ============================================================ */
#include "syscall.h"
#include "gdt.h"
#include "sched.h"

/* Print callback provided by the kernel (VGA output). */
static print_fn kprint = 0;

void syscall_set_print(print_fn fn) { kprint = fn; }

/* sched.c provides the IDT gate installer */
/* Assembly-provided helpers (in syscall_asm.asm) */
extern void syscall_stub(void);              /* int 0x80 handler entry */
extern void switch_to_user(unsigned int user_eip, unsigned int user_esp);

/* 0xEE = present, DPL3, 32-bit interrupt gate (callable from ring 3). */
#define IDT_GATE_DPL3 0xEE

void syscall_init(void)
{
    /* Install int 0x80 as a DPL=3 interrupt gate so ring 3 can invoke it. */
    idt_set_gate(0x80, (unsigned int)(unsigned long)syscall_stub,
                 KERNEL_CS, IDT_GATE_DPL3);
    /* CRITICAL: actually load the IDT into the CPU.  Without lidt the
     * user-mode int 0x80 hits the BIOS/stale IDT -> #GP(0x402). */
    idt_load();
}

unsigned int syscall_dispatch(unsigned int num, unsigned int a,
                              unsigned int b, unsigned int c)
{
    (void)c;
    switch (num) {
    case SYS_PRINT:
        if (kprint) kprint((const char *)a, b);
        return b;

    case SYS_GETPID:
        return (unsigned int)current_task;

    case SYS_EXIT:
        /* The assembly stub handles the actual ring3->ring0 return.
         * We simply mark the current task as finished here. */
        return 0;

    default:
        return 0xFFFFFFFF;      /* unknown syscall */
    }
}

void syscall_launch_user(void)
{
    /* Set up the kernel stack used by the CPU on ring3->ring0 interrupt.
     * Use the well-known kernel stack top. */
    tss_set_kernel_stack(0x90000, KERNEL_DS);

    /* A dedicated 4KB user stack allocated for the demo program. */
    unsigned int user_stack_top = 0x94000;   /* below 0x90000 kernel stack,
                                              * above RAM disk pages */

    switch_to_user((unsigned int)(unsigned long)user_program, user_stack_top);
}
