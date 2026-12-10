/* ============================================================
 *  nightglean kernel - GDT & TSS interface
 *  Build 007: Ring 3 user mode
 *
 *  Segment selectors:
 *    0x00  null
 *    0x08  kernel code   (DPL 0)
 *    0x10  kernel data   (DPL 0)
 *    0x1B  user code     (DPL 3, RPL 3)
 *    0x23  user data     (DPL 3, RPL 3)
 *    0x28  TSS
 * ============================================================ */
#ifndef NG_GDT_H
#define NG_GDT_H

#define KERNEL_CS 0x08
#define KERNEL_DS 0x10
#define USER_CS   0x1B
#define USER_DS   0x23
#define TSS_SEL   0x28

/* 32-bit TSS structure (104 bytes) */
struct tss_entry {
    unsigned int  prev_tss;      /* 0 */
    unsigned int  esp0;          /* 4  - kernel stack for ring0 on user IRQ */
    unsigned int  ss0;           /* 8  - kernel stack segment */
    unsigned int  esp1, ss1;
    unsigned int  esp2, ss2;
    unsigned int  cr3;
    unsigned int  eip, eflags;
    unsigned int  eax, ecx, edx, ebx;
    unsigned int  esp, ebp, esi, edi;
    unsigned int  es, cs, ss, ds, fs, gs;
    unsigned int  ldt;
    unsigned short trap, iomap_base;
} __attribute__((packed));

/* Install our full GDT (kernel + user segments + TSS) and load the TR. */
void gdt_install(void);

/* Set the kernel stack pointer used when transitioning ring3 -> ring0. */
void tss_set_kernel_stack(unsigned int esp0, unsigned int ss0);

#endif
