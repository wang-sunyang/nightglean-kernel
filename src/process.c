/* ============================================================
 *  nightglean kernel - Processes with independent address spaces
 *  Build 009
 *
 *  Each process owns a page directory + page table (its CR3).
 *  Kernel pages are identity-mapped and supervisor-only in EVERY
 *  directory (so ring0 code runs the same in any address space).
 *  User code/string/stack pages are U/S=1 and shared.
 *  The PRIVATE data page (virtual 0x40000) maps to a DIFFERENT
 *  physical page per process -> the same virtual address yields
 *  different data depending on which process is running.
 * ============================================================ */
#include "process.h"
#include "pmm.h"

struct process_space {
    unsigned int pd[1024] __attribute__((aligned(4096)));   /* page directory */
    unsigned int pt[1024] __attribute__((aligned(4096)));   /* page table for first 4MB */
    unsigned int private_phys;                              /* physical page for 0x40000 */
};

static struct process_space spaces[MAX_PROCESSES];
static unsigned int kernel_cr3 = 0;

/* Read current CR3 (the kernel page directory set up in setup_paging). */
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

/* Virtual pages that must be user-accessible (U/S=1) in every process. */
static int is_user_page(unsigned int vaddr)
{
    return (vaddr == 0x10000u ||     /* user code */
            vaddr == 0x11000u ||     /* user strings */
            vaddr == 0x12000u ||     /* user strings (cont.) */
            vaddr == 0x93000u ||     /* user stack (lower) */
            vaddr == 0x94000u);      /* user stack (upper) */
}

void process_init(void)
{
    kernel_cr3 = read_cr3();         /* remember kernel PD for later return */

    /* The kernel PD maps the full 128MB.  Copy ALL its PDE entries into
     * each process PD so kernel-space (and PMM-allocated private pages,
     * which live above 1MB) remains identity-mapped, then override PDE[0]
     * with the process's own (user-permission) page table. */
    unsigned int *kpd = (unsigned int *)(unsigned long)kernel_cr3;

    for (int p = 0; p < MAX_PROCESSES; p++) {
        struct process_space *s = &spaces[p];

        /* Copy the kernel's page-directory entries (supervisor mappings). */
        for (int i = 0; i < 1024; i++) {
            s->pd[i] = kpd[i];
        }

        /* Allocate a distinct physical page for this process's private data. */
        void *page = pmm_alloc_page();
        s->private_phys = (unsigned int)(unsigned long)page;

        /* Fill the private page with a unique marker character.  The kernel
         * sees it via identity mapping (physical address == virtual here). */
        unsigned char *pp = (unsigned char *)page;
        for (int i = 0; i < 4096; i++) pp[i] = 0;
        pp[0] = (unsigned char)('A' + p);   /* 'A' for proc0, 'B' for proc1 */
        pp[1] = '\0';

        /* --- Build page table for the first 4MB (identity mapping) --- */
        for (int i = 0; i < 1024; i++) {
            unsigned int vaddr = i * 4096;
            unsigned int phys  = vaddr;      /* identity by default */
            unsigned int flags = 0x03;       /* P + RW, SUPERVISOR */

            if (is_user_page(vaddr)) {
                flags = 0x07;                /* + U/S -> ring3 accessible */
            }

            /* Private data page: SAME virtual 0x40000, DIFFERENT physical. */
            if (vaddr == PROC_PRIVATE_VADDR) {
                phys  = s->private_phys;
                flags = 0x07;                /* user accessible */
            }

            s->pt[i] = phys | flags;
        }

        /* --- Build page directory: only PDE[0] is needed for the first 4MB --- */
        for (int i = 0; i < 1024; i++) {
            s->pd[i] = 0;                    /* rest unmapped */
        }
        /* PDE[0] -> this process's page table, U/S=1 so the PTE U/S bits work */
        s->pd[0] = (unsigned int)(unsigned long)s->pt | 0x07;
    }
}

void process_switch(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return;
    write_cr3((unsigned int)(unsigned long)spaces[idx].pd);
}

unsigned int process_kernel_cr3(void)
{
    return kernel_cr3;
}

char *process_private_page(int idx)
{
    if (idx < 0 || idx >= MAX_PROCESSES) return 0;
    return (char *)(unsigned long)spaces[idx].private_phys;
}
