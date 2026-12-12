/* ============================================================
 *  nightglean kernel - Scheduler / Multitasking
 *  Build 005
 *
 *  - IDT with 256 entries, IRQ0 -> timer_isr via irq0_stub
 *  - 8259A PIC remapped to vectors 32..47
 *  - 8253 PIT channel 0 @ ~100 Hz
 *  - Round-robin preemptive scheduler over up to 8 kernel tasks
 * ============================================================ */
#include "sched.h"
#include "pmm.h"
#include "process.h"

/* --- Assembly routines --- */
extern void idt_flush(unsigned int);
extern void irq0_stub(void);
extern void exception_stub(void);
extern void start_first_task(unsigned int);

/* --- x86 port I/O --- */
static inline void outb(unsigned short port, unsigned char val)
{
    __asm__ volatile ("outb %0, %1" :: "a"(val), "d"(port));
}
static inline unsigned char inb(unsigned short port)
{
    unsigned char r;
    __asm__ volatile ("inb %1, %0" : "=a"(r) : "d"(port));
    return r;
}

/* ------------------------------------------------------------
 *  IDT: 256 interrupt gate descriptors (8 bytes each)
 * ------------------------------------------------------------ */
struct idt_entry {
    unsigned short base_lo;     /* offset bits 0..15 */
    unsigned short sel;         /* code segment selector = 0x08 */
    unsigned char  always0;
    unsigned char  flags;       /* 0x8E = present, ring0, 32-bit int gate */
    unsigned short base_hi;     /* offset bits 16..31 */
} __attribute__((packed));

struct idt_ptr {
    unsigned short limit;
    unsigned int base;
} __attribute__((packed));

static struct idt_entry idt[256];
static struct idt_ptr   idtp;

void idt_set_gate(int num, unsigned int base, unsigned short sel, unsigned char flags)
{
    idt[num].base_lo = base & 0xFFFF;
    idt[num].base_hi = (base >> 16) & 0xFFFF;
    idt[num].sel     = sel;
    idt[num].always0 = 0;
    idt[num].flags   = flags;
}

/* Load the IDT into the CPU (lidt). Exposed so the syscall gate can be
 * installed and made live before the scheduler starts. */
void idt_load(void)
{
    idtp.limit = sizeof(idt) - 1;
    idtp.base  = (unsigned int)(unsigned long)idt;
    idt_flush((unsigned int)(unsigned long)&idtp);
}

static void idt_init(void)
{
    /* Default all entries to a halting exception stub */
    for (int i = 0; i < 256; i++) {
        idt_set_gate(i, (unsigned int)(unsigned long)exception_stub, 0x08, 0x8E);
    }
    /* IRQ0 -> vector 32 -> our timer stub */
    idt_set_gate(32, (unsigned int)(unsigned long)irq0_stub, 0x08, 0x8E);

    idt_load();
}

/* ------------------------------------------------------------
 *  8259A PIC remap: master IRQ0-7 -> vectors 32..39,
 *                    slave  IRQ8-15 -> vectors 40..47
 * ------------------------------------------------------------ */
static void pic_remap(void)
{
    /* Start init sequence (cascade mode) */
    outb(0x20, 0x11);
    outb(0xA0, 0x11);
    /* Vector offsets */
    outb(0x21, 0x20);            /* master base = 32 */
    outb(0xA1, 0x28);            /* slave  base = 40 */
    /* Cascade wiring */
    outb(0x21, 0x04);            /* IRQ2 connects to slave */
    outb(0xA1, 0x02);
    /* 8086 mode */
    outb(0x21, 0x01);
    outb(0xA1, 0x01);
    /* Unmask all IRQs (including IRQ0) */
    outb(0x21, 0x00);
    outb(0xA1, 0x00);
}

/* ------------------------------------------------------------
 *  8253 PIT channel 0: rate generator, ~100 Hz.
 *  divisor = 1193180 / 100 = 11931
 * ------------------------------------------------------------ */
static void pit_init(void)
{
    unsigned int divisor = 1193180 / 100;
    outb(0x43, 0x36);                    /* ch0, lo/hi, mode 3, binary */
    outb(0x40, (unsigned char)(divisor & 0xFF));
    outb(0x40, (unsigned char)((divisor >> 8) & 0xFF));
}

/* ------------------------------------------------------------
 *  Task table and scheduler state
 * ------------------------------------------------------------ */
static struct task tasks[MAX_TASKS];
volatile unsigned int timer_ticks = 0;
int current_task = 0;
static int task_count = 0;

/* Stack size per task: 1 physical page (4KB) */
#define TASK_STACK_SIZE 4096

/* Build an initial register frame on a fresh task stack so that
 * `popad` + `iret` in start_first_task/irq0_stub enters `entry`.
 * Returns the ESP pointing at the frame (EDI slot). */
static unsigned int make_task_stack(void (*entry)(void))
{
    void *page = pmm_alloc_page();
    if (!page) return 0;

    unsigned char *stack = (unsigned char *)page;
    unsigned int *top = (unsigned int *)(stack + TASK_STACK_SIZE);

    /* iret frame pushed last so it ends up at highest addresses */
    *(--top) = 0x202;                       /* EFLAGS: IF=1 */
    *(--top) = 0x08;                        /* CS = kernel code selector */
    *(--top) = (unsigned int)(unsigned long)entry;  /* EIP = task entry */

    /* pushad frame: EAX ECX EDX EBX ESP EBP ESI EDI pushed in that order;
     * popad restores EDI ESI EBP (skip ESP) EBX EDX ECX EAX.
     * We lay them out so after popad all GPRs are zero. */
    *(--top) = 0;   /* EAX */
    *(--top) = 0;   /* ECX */
    *(--top) = 0;   /* EDX */
    *(--top) = 0;   /* EBX */
    *(--top) = 0;   /* dummy ESP slot */
    *(--top) = 0;   /* EBP */
    *(--top) = 0;   /* ESI */
    *(--top) = 0;   /* EDI  <- ESP must point here */

    return (unsigned int)(unsigned long)top;
}

int sched_create_task(void (*entry)(void))
{
    if (task_count >= MAX_TASKS) return -1;
    unsigned int esp = make_task_stack(entry);
    if (!esp) return -1;

    struct task *t = &tasks[task_count];
    t->id        = task_count;
    t->stack_top = esp;
    t->stack     = (unsigned char *)(esp & ~(TASK_STACK_SIZE - 1));
    t->used      = 1;
    task_count++;
    return task_count - 1;
}

void sched_init(void)
{
    idt_init();
    pic_remap();
    pit_init();
    current_task = 0;
}

void sched_start(void)
{
    if (task_count == 0) return;
    current_task = 0;
    /* Interrupts are enabled by the first task's iret (EFLAGS IF=1
     * in its prepared frame).  Do NOT sti here: that would let a
     * timer IRQ fire on kernel_main's stack before we ever switch. */
    start_first_task(tasks[0].stack_top);
}

/* Timer ISR: save current ESP, pick next task round-robin, return its ESP.
 * `current_esp` points at the current task's pushad frame. */
unsigned int timer_isr(unsigned int current_esp)
{
    timer_ticks++;

    /* Build 010: if user processes are being preempted, delegate to the
     * process scheduler (round-robin CR3 + frame switch). */
    if (process_mode) {
        return process_timer_tick(current_esp);
    }

    /* Legacy Build 005 ring-0 task scheduling (unused in build 010). */
    if (task_count <= 1) return 0;

    /* Save where the interrupted task should resume. */
    tasks[current_task].stack_top = current_esp;

    /* Round robin: next used task. */
    int next = current_task;
    for (int i = 0; i < task_count; i++) {
        next = (next + 1) % task_count;
        if (tasks[next].used) break;
    }
    current_task = next;

    return tasks[next].stack_top;
}
