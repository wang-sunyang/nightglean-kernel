/* ============================================================
 *  nightglean kernel - System call dispatcher + ring3 launcher
 *  Build 007: Ring 3 user mode
 * ============================================================ */
#include "syscall.h"
#include "gdt.h"
#include "sched.h"
#include "process.h"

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

/* Build 008: validate that a userspace-supplied buffer really belongs to
 * the user address space.  Prevents ring 3 from tricking the kernel into
 * reading/writing arbitrary kernel memory through a syscall. */
int syscall_valid_user_range(unsigned int ptr, unsigned int len)
{
    if (len == 0) return 1;
    unsigned int end = ptr + len;
    if (end < ptr) return 0;                    /* overflow */

    /* Every byte must lie inside one of the whitelisted user pages. */
    int in_code    = (ptr >= USER_CODE_PAGE   && end <= USER_CODE_PAGE   + 0x1000);
    int in_data    = (ptr >= USER_DATA_PAGE   && end <= USER_DATA_PAGE   + 0x1000);
    int in_data2   = (ptr >= USER_DATA_PAGE2  && end <= USER_DATA_PAGE2  + 0x1000);
    int in_stack   = (ptr >= USER_STACK_BASE  && end <= USER_STACK_TOP);
    int in_private = (ptr >= PROC_PRIVATE_VADDR && end <= PROC_PRIVATE_VADDR + 0x1000);

    return (in_code || in_data || in_data2 || in_stack || in_private) ? 1 : 0;
}

unsigned int syscall_dispatch(unsigned int num, unsigned int a,
                              unsigned int b, unsigned int c)
{
    (void)c;
    switch (num) {
    case SYS_PRINT:
        /* Reject pointers that escape the user address space.  Returning
         * 0xFFFFFFFF signals an error to the caller without dereferencing
         * the bad pointer (which could be VGA, kernel data, or a page table). */
        if (!syscall_valid_user_range(a, b)) {
            return 0xFFFFFFFEu;                 /* EINVAL-ish */
        }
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

/* Common launcher used by both builds.  Switches to the given address
 * space (CR3) then irets into the shared ring3 user program. */
void syscall_launch_process(int idx)
{
    /* Kernel stack for ring3->ring0 transitions (same for all processes). */
    tss_set_kernel_stack(0x90000, KERNEL_DS);

    /* Load this process's page directory -> its private page mapping. */
    process_switch(idx);

    /* Dedicated user stack virtual address (mapped user in every process). */
    unsigned int user_stack_top = 0x94000;

    switch_to_user((unsigned int)(unsigned long)user_program, user_stack_top);
}

void syscall_launch_user(void)
{
    syscall_launch_process(0);
}
