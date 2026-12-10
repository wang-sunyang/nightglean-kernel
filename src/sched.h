/* ============================================================
 *  nightglean kernel - Scheduler / Multitasking interface
 *  Build 005
 * ============================================================ */
#ifndef NG_SCHED_H
#define NG_SCHED_H

#define MAX_TASKS 8

/* Register frame layout pushed by irq0_stub (pushad = 8 dwords).
 * Offsets are relative to the ESP passed to timer_isr(). */
struct context_frame {
    unsigned int edi, esi, ebp, esp_dummy, ebx, edx, ecx, eax;
    unsigned int eip;       /* 8 * 4 = 32 */
    unsigned int cs;        /* 36 */
    unsigned int eflags;    /* 40 */
};

/* Task control block */
struct task {
    unsigned int id;
    unsigned int stack_top;     /* saved ESP of this task's kernel stack */
    unsigned char *stack;       /* base of allocated stack page(s) */
    int used;
};

/* Install an IDT gate and load the IDT (for the syscall DPL3 gate). */
void idt_set_gate(int num, unsigned int base, unsigned short sel, unsigned char flags);
void idt_load(void);

/* Initialize IDT, PIC, PIT and the scheduler. Call once from kernel_main. */
void sched_init(void);

/* Start the first task (never returns). */
void sched_start(void);

/* Called by the IRQ0 assembly stub. Returns next task's ESP or 0. */
unsigned int timer_isr(unsigned int current_esp);

/* Create a task. entry is a void(*)(void) kernel function. */
int sched_create_task(void (*entry)(void));

/* Current tick count (volatile, updated by ISR). */
extern volatile unsigned int timer_ticks;

/* Current running task index. */
extern int current_task;

#endif
