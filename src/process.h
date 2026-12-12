/* ============================================================
 *  nightglean kernel - Process / address-space interface
 *  Build 010: Preemptive multi-process scheduling
 * ============================================================ */
#ifndef NG_PROCESS_H
#define NG_PROCESS_H

#define MAX_PROCESSES          2
#define PROC_PRIVATE_VADDR     0x40000u
#define PROC_KERNEL_STACK_BASE 0x80000u   /* kernel stacks: 0x80000, 0x81000 */
#define PROC_KERNEL_STACK_SIZE 0x1000u
#define PROC_USER_STACK        0x94000u

/* Set up page directories, private data pages and initial kernel frames. */
void process_init(void);

/* Switch to process idx's address space (loads its CR3). */
void process_switch(int idx);

unsigned int process_kernel_cr3(void);
char *process_private_page(int idx);

/* --- Build 010: preemptive scheduling --- */
/* Set process_mode and iret into process 0 (never returns). */
void process_sched_start(void);

/* Called by timer_isr when a user process is running.  Saves current
 * process frame, round-robins to next, switches CR3, returns next ESP. */
unsigned int process_timer_tick(unsigned int current_esp);

/* 1 while user processes are being preemptively scheduled. */
extern int process_mode;

#endif
