/* ============================================================
 *  nightglean kernel - GDT & TSS
 *  Build 007: Ring 3 user mode
 *
 *  We rebuild the GDT from scratch inside the kernel (the bootloader's
 *  3-entry GDT is not enough).  Also install a TSS so the CPU knows
 *  which kernel stack to use when an interrupt/exception from ring 3
 *  switches back to ring 0.
 * ============================================================ */
#include "gdt.h"

/* --- 64-bit GDT descriptor --- */
struct gdt_entry {
    unsigned short limit_low;
    unsigned short base_low;
    unsigned char  base_middle;
    unsigned char  access;
    unsigned char  granularity;   /* limit high nibble + flags */
    unsigned char  base_high;
} __attribute__((packed));

struct gdtr {
    unsigned short limit;
    unsigned int base;
} __attribute__((packed));

#define GDT_ENTRIES 6
static struct gdt_entry gdt[GDT_ENTRIES];
static struct gdtr      gdtp;
static struct tss_entry tss;

/* Assembly routine (in interrupt.asm) */
extern void gdt_flush(unsigned int);

/* Set one flat 4GB descriptor.
 * access:  0x9A = kernel code, 0x92 = kernel data,
 *          0xFA = user code (DPL3), 0xF2 = user data (DPL3)
 * gran:    0xCF = 4K granularity, 32-bit, limit=0xF */
static void gdt_set_gate(int num, unsigned int base, unsigned int limit,
                         unsigned char access, unsigned char gran)
{
    gdt[num].limit_low   = limit & 0xFFFF;
    gdt[num].base_low    = base & 0xFFFF;
    gdt[num].base_middle = (base >> 16) & 0xFF;
    gdt[num].access      = access;
    gdt[num].granularity = (gran & 0xF0) | ((limit >> 16) & 0x0F);
    gdt[num].base_high   = (base >> 24) & 0xFF;
}

/* Encode the TSS descriptor into gdt[5] (selector 0x28). */
static void gdt_set_tss(unsigned int base, unsigned int limit)
{
    unsigned int i = 5;
    gdt[i].limit_low   = limit & 0xFFFF;
    gdt[i].base_low    = base & 0xFFFF;
    gdt[i].base_middle = (base >> 16) & 0xFF;
    gdt[i].access      = 0x89;   /* present, DPL0, type=1001 (32-bit TSS available) */
    gdt[i].granularity = ((limit >> 16) & 0x0F) | 0x40;  /* 32-bit, granularity=0 (bytes) */
    gdt[i].base_high   = (base >> 24) & 0xFF;
}

/* Load the task register with our TSS selector. */
static void tss_flush(void)
{
    __asm__ volatile ("ltr %0" :: "r"((unsigned short)TSS_SEL));
}

void tss_set_kernel_stack(unsigned int esp0, unsigned int ss0)
{
    tss.esp0 = esp0;
    tss.ss0  = ss0;
}

void gdt_install(void)
{
    gdtp.limit = sizeof(gdt) - 1;
    gdtp.base  = (unsigned int)(unsigned long)gdt;

    /* 0: null */
    gdt_set_gate(0, 0, 0, 0, 0);
    /* 1: kernel code (0x08) */
    gdt_set_gate(1, 0, 0xFFFFFFFF, 0x9A, 0xCF);
    /* 2: kernel data (0x10) */
    gdt_set_gate(2, 0, 0xFFFFFFFF, 0x92, 0xCF);
    /* 3: user code (0x1B = index3, RPL3) */
    gdt_set_gate(3, 0, 0xFFFFFFFF, 0xFA, 0xCF);
    /* 4: user data (0x23 = index4, RPL3) */
    gdt_set_gate(4, 0, 0xFFFFFFFF, 0xF2, 0xCF);
    /* 5: TSS (0x28) */
    for (unsigned int i = 0; i < sizeof(tss); i++) ((unsigned char *)&tss)[i] = 0;
    tss.ss0  = KERNEL_DS;
    tss.esp0 = 0x90000;          /* default, overwritten via tss_set_kernel_stack */
    tss.iomap_base = sizeof(tss);
    gdt_set_tss((unsigned int)(unsigned long)&tss, sizeof(tss) - 1);

    gdt_flush((unsigned int)(unsigned long)&gdtp);
    tss_flush();
}
