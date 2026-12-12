/* ============================================================
 *  nightglean kernel - Processes with independent address spaces
 *  Build 010: Preemptive multi-process scheduling
 *
 *  Each process owns a page directory (CR3), a private data page,
 *  and a KERNEL stack holding its saved interrupt frame.  The PIT
 *  timer preempts ring-3 user processes; the ISR saves the current
 *  frame + CR3, round-robins to the next process, switches CR3 and
 *  TSS.esp0, then returns the next process's saved ESP so that
 *  `popad + iret` resumes it transparently.
 * ============================================================ */
#include "process.h"
#include "pmm.h"
#include "gdt.h"
#include "sched.h"

struct process_space {
    unsigned int pd[1024] __attribute__((aligned(4096)));   /* page directory */
    unsigned int pt[1024] __attribute__((aligned(4096)));   /* page table 0-4MB */
    unsigned int private_phys;                              /* physical page for 0x40000 */
    unsigned int kernel_stack_top;                          /* top of this proc's kernel stack */
    unsigned int saved_esp;                                 /* saved ESP (interrupt frame) */
    unsigned int switches;                                  /* times scheduled */
};

static struct process_space spaces[MAX_PROCESSES];
static unsigned int kernel_cr3 = 0;
static int current_proc = 0;
int process_mode = 0;                     /* 1 while preempting user processes */

/* Assembly helper: load an ESP and `popad + iret` into the frame. */
extern void start_first_task(unsigned int esp);

/* --- CR3 helpers --- */
static unsigned int read_cr3(void)
{
    unsigned int cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}
static void write_cr3(unsigned int cr3)
{
    __asm__ volatile ("mov %0, %%cr3" :: "r"(cr3));
}

/* --- minimal VGA text output (kernel side, for scheduler stats) --- */
static volatile unsigned short *vga = (volatile unsigned short *)0xB8000;
static void putc(int row, int col, char c, unsigned char color)
{
    vga[row * 80 + col] = ((unsigned short)color << 8) | (unsigned char)c;
}
static void puts_at(int row, int col, const char *s, unsigned char color)
{
    while (*s) putc(row, col++, *s++, color);
}
static void putdec(int row, int col, unsigned int v, unsigned char color)
{
    char buf[12];
    int n = 0;
    if (!v) buf[n++] = '0';
    while (v) { buf[n++] = '0' + (v % 10); v /= 10; }
    for (int i = 0; i < n; i++) putc(row, col + i, buf[n - 1 - i], color);
}
static void puthex8(int row, int col, unsigned int v, unsigned char color)
{
    const char h[] = "0123456789ABCDEF";
    for (int i = 0; i < 8; i++) putc(row, col + i, h[(v >> (28 - i * 4)) & 0xF], color);
}

/* Virtual pages accessible from ring 3 in every process. */
static int is_user_page(unsigned int vaddr)
{
    return (vaddr == 0x10000u || vaddr == 0x11000u || vaddr == 0x12000u ||
            vaddr == 0x93000u || vaddr == 0x94000u ||
            vaddr == PROC_PRIVATE_VADDR);
}

/* Build an initial ring-3 interrupt frame on a kernel stack so that
 * `popad + iret` enters user mode with IF=1 (timer can preempt).
 * Layout (low->high): EDI ESI EBP ESPdummy EBX EDX ECX EAX |
 *                     EIP CS EFLAGS userESP userSS */
static unsigned int build_initial_frame(unsigned int stack_top,
                                        unsigned int user_eip,
                                        unsigned int user_esp)
{
    unsigned int *top = (unsigned int *)(unsigned long)stack_top;
    *(--top) = 0x23;          /* SS  (user data, RPL3) */
    *(--top) = user_esp;      /* ESP (user stack) */
    *(--top) = 0x202;         /* EFLAGS: IF=1 -> timer can preempt ring3 */
    *(--top) = 0x1B;          /* CS  (user code, RPL3) */
    *(--top) = user_eip;      /* EIP = user program entry */
    /* pushad frame: after popad these land in EDI..EAX (all zero) */
    *(--top) = 0;             /* EAX */
    *(--top) = 0;             /* ECX */
    *(--top) = 0;             /* EDX */
    *(--top) = 0;             /* EBX */
    *(--top) = 0;             /* ESP dummy (skipped by popad) */
    *(--top) = 0;             /* EBP */
    *(--top) = 0;             /* ESI */
    *(--top) = 0;             /* EDI  <- ESP points here */
    return (unsigned int)(unsigned long)top;
}

extern void user_program(void);

void process_init(void)
{
    kernel_cr3 = read_cr3();
    unsigned int *kpd = (unsigned int *)(unsigned long)kernel_cr3;

    for (int p = 0; p < MAX_PROCESSES; p++) {
        struct process_space *s = &spaces[p];

        /* Copy kernel PD (identity mappings for kernel + high RAM). */
        for (int i = 0; i < 1024; i++) s->pd[i] = kpd[i];

        /* Distinct physical page for this process's private data. */
        void *page = pmm_alloc_page();
        s->private_phys = (unsigned int)(unsigned long)page;
        unsigned char *pp = (unsigned char *)page;
        for (int i = 0; i < 4096; i++) pp[i] = 0;
        pp[0] = (unsigned char)('A' + p);
        pp[1] = '\0';

        /* Build page table for first 4MB. */
        for (int i = 0; i < 1024; i++) {
            unsigned int vaddr = i * 4096;
            unsigned int phys  = vaddr;
            unsigned int flags = 0x03;               /* supervisor by default */
            if (vaddr == PROC_PRIVATE_VADDR) {
                phys = s->private_phys;
                flags = 0x07;
            } else if (is_user_page(vaddr)) {
                flags = 0x07;                        /* user accessible */
            }
            s->pt[i] = phys | flags;
        }
        s->pd[0] = (unsigned int)(unsigned long)s->pt | 0x07;  /* PDE0 -> our PT */

        /* Own kernel stack + initial ring3 frame. */
        s->kernel_stack_top = PROC_KERNEL_STACK_BASE +
                              p * PROC_KERNEL_STACK_SIZE + PROC_KERNEL_STACK_SIZE;
        s->saved_esp = build_initial_frame(s->kernel_stack_top,
                                           (unsigned int)(unsigned long)user_program,
                                           PROC_USER_STACK);
        s->switches = 0;
    }
}

/* Display per-process scheduling statistics (proof of preemption). */
static void show_stats(int active)
{
    /* Read each process's PRIVATE counter (virtual 0x40001 mapped to a
     * different physical page per process).  Both growing => both processes
     * are actually executing the same loop under preemption. */
    unsigned int ca = (unsigned char)process_private_page(0)[1];
    unsigned int cb = (unsigned char)process_private_page(1)[1];

    puts_at(18, 4, "PREEMPTIVE SCHEDULING (PIT 100Hz, IF=1, ring3 preempted):", 0x0B);
    puts_at(19, 4, "PROC A private[0x40001] = ", 0x0A);
    putdec(19, 31, ca, 0x0E);
    puts_at(19, 40, "  switches = ", 0x0A);
    putdec(19, 53, spaces[0].switches, 0x0E);
    puts_at(20, 4, "PROC B private[0x40001] = ", 0x0B);
    putdec(20, 31, cb, 0x0E);
    puts_at(20, 40, "  switches = ", 0x0B);
    putdec(20, 53, spaces[1].switches, 0x0E);
    puts_at(21, 4, "active = ", 0x0F);
    putc(21, 13, 'A' + active, 0x0E);
    puts_at(21, 15, "  CR3 = 0x", 0x0F);
    puthex8(21, 25, read_cr3(), 0x09);
    puts_at(22, 4, "SAME code + SAME vaddr 0x40000, DIFFERENT CR3 -> A vs B", 0x0F);
}

void process_sched_start(void)
{
    process_mode = 1;
    current_proc = 0;
    show_stats(0);

    /* Load process 0 CR3 and its kernel stack as esp0. */
    write_cr3((unsigned int)(unsigned long)spaces[0].pd);
    tss_set_kernel_stack(spaces[0].kernel_stack_top - 16, KERNEL_DS);

    /* popad + iret into ring 3 (never returns). */
    start_first_task(spaces[0].saved_esp);
}

unsigned int process_timer_tick(unsigned int current_esp)
{
    /* Save the interrupted process's frame. */
    spaces[current_proc].saved_esp = current_esp;

    /* Round-robin to the other process. */
    int next = (current_proc + 1) % MAX_PROCESSES;
    current_proc = next;
    spaces[next].switches++;

    /* Switch to the next process's address space. */
    write_cr3((unsigned int)(unsigned long)spaces[next].pd);
    tss_set_kernel_stack(spaces[next].kernel_stack_top - 16, KERNEL_DS);

    show_stats(next);
    return spaces[next].saved_esp;
}

void process_switch(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return;
    write_cr3((unsigned int)(unsigned long)spaces[idx].pd);
}
unsigned int process_kernel_cr3(void) { return kernel_cr3; }
char *process_private_page(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return 0;
    return (char *)(unsigned long)spaces[idx].private_phys;
}
