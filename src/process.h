/* ============================================================
 *  nightglean kernel - Process / address-space interface
 *  Build 009: Multiple processes with independent CR3 spaces
 * ============================================================ */
#ifndef NG_PROCESS_H
#define NG_PROCESS_H

#define MAX_PROCESSES   2

/* Virtual address of each process's PRIVATE data page.  All processes
 * use the SAME virtual address, but each CR3 maps it to a DIFFERENT
 * physical page -> proving independent address spaces. */
#define PROC_PRIVATE_VADDR  0x40000u

/* Set up the two process page directories and their private data pages. */
void process_init(void);

/* Switch to process idx's address space (loads its CR3). */
void process_switch(int idx);

/* Get the current physical page directory (for returning to kernel space). */
unsigned int process_kernel_cr3(void);

/* Get a pointer to a process's private data page (kernel identity view). */
char *process_private_page(int idx);

#endif
