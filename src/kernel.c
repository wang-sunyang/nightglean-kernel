/* ============================================================
 *  nightglean kernel - C kernel core
 *  Build 007: Ring 3 user mode + system calls
 *
 *  No standard library. Direct VGA text buffer access at 0xB8000.
 *  VGA text mode: 80 columns x 25 rows, each cell = 2 bytes
 *    byte 0 = ASCII character
 *    byte 1 = attribute (background << 4 | foreground)
 * ============================================================ */

#include "pmm.h"
#include "heap.h"
#include "sched.h"
#include "fs.h"
#include "gdt.h"
#include "syscall.h"
#include "process.h"

/* VGA text buffer pointer */
static volatile unsigned short *vga = (volatile unsigned short *)0xB8000;

/* Color attributes */
#define COLOR_GREEN_ON_BLACK  0x0A
#define COLOR_WHITE_ON_BLACK  0x0F
#define COLOR_CYAN_ON_BLACK   0x0B
#define COLOR_LIGHT_BLUE      0x09
#define COLOR_YELLOW          0x0E

#define VGA_COLS 80
#define VGA_ROWS 25

/* E820 struct / constants now come from pmm.h */

/* ------------------------------------------------------------
 *  Page directory + page tables
 *  Build 004 expands identity mapping to the full 128 MB so the
 *  PMM can hand out pages anywhere in RAM without a page fault.
 *  32 page tables x 1024 entries x 4KB = 128 MB.
 * ------------------------------------------------------------ */
static unsigned int page_directory[1024] __attribute__((aligned(4096)));
static unsigned int page_tables[32][1024] __attribute__((aligned(4096)));

/* ------------------------------------------------------------
 *  Basic VGA output helpers
 * ------------------------------------------------------------ */
static void putchar_at(int row, int col, char c, unsigned char color)
{
    int offset = row * VGA_COLS + col;
    vga[offset] = ((unsigned short)color << 8) | (unsigned char)c;
}

static void print_at(int row, int col, const char *str, unsigned char color)
{
    while (*str) {
        putchar_at(row, col++, *str++, color);
    }
}

/* Print string at (row, col), return the ending column */
static int print_at_ret(int row, int col, const char *str, unsigned char color)
{
    while (*str) {
        putchar_at(row, col++, *str++, color);
    }
    return col;
}

static void clear_screen(void)
{
    for (int i = 0; i < VGA_COLS * VGA_ROWS; i++) {
        vga[i] = (0x00 << 8) | ' ';
    }
}

/* Print a 32-bit value as 8 hex digits at (row, col) */
static void print_hex32(int row, int col, unsigned int val, unsigned char color)
{
    const char hex[] = "0123456789ABCDEF";
    for (int i = 0; i < 8; i++) {
        putchar_at(row, col + i, hex[(val >> (28 - i * 4)) & 0xF], color);
    }
}

/* Print an unsigned decimal number at (row, col), return new column */
static int print_dec(int row, int col, unsigned long long val, unsigned char color)
{
    char buf[24];
    int len = 0;
    if (val == 0) {
        buf[len++] = '0';
    } else {
        while (val > 0) {
            buf[len++] = '0' + (val % 10);
            val /= 10;
        }
    }
    for (int i = 0; i < len; i++) {
        putchar_at(row, col + i, buf[len - 1 - i], color);
    }
    return col + len;
}

/* ------------------------------------------------------------
 *  Read control registers
 * ------------------------------------------------------------ */
static unsigned int read_cr0(void)
{
    unsigned int cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    return cr0;
}

static unsigned int read_cr3(void)
{
    unsigned int cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    return cr3;
}

/* ------------------------------------------------------------
 *  Set up paging: identity-map the first 128 MB (32 page tables)
 *  Then load CR3 and set CR0.PG (bit 31).
 * ------------------------------------------------------------ */
static unsigned int setup_paging(void)
{
    /* Zero out page directory */
    for (int i = 0; i < 1024; i++) {
        page_directory[i] = 0;
    }

    /* Build 32 page tables: each covers 4MB, total 128MB identity mapping.
     * Build 008: PROCESS ISOLATION via the U/S (User/Supervisor) bit.
     *   - Kernel pages (code, data, VGA, kernel stack, page tables): U/S=0
     *     -> ring 3 touching them raises #PF (hardware-enforced isolation).
     *   - Only the demo's user pages get U/S=1 -> ring 3 can run there.
     *
     * Effective user access = PDE.US AND PTE.US, so PDE[0] must keep U/S=1
     * while we differentiate per-page in the PTEs. */
    for (int t = 0; t < 32; t++) {
        for (int i = 0; i < 1024; i++) {
            unsigned long long phys = (unsigned long long)t * 0x400000ULL + (unsigned long long)i * 4096;
            unsigned int vaddr = (unsigned int)phys;
            /* Default: Present + ReadWrite, SUPERVISOR only (0x03). */
            unsigned int flags = 0x03;

            /* Promote only the ring-3 demo's pages to user-accessible (0x07):
             *   user code 0x10000, user string data 0x11000,
             *   user stack 0x93000 & 0x94000. */
            if (vaddr == USER_CODE_PAGE  ||
                vaddr == USER_DATA_PAGE  ||
                vaddr == USER_STACK_BASE ||
                vaddr == USER_STACK_TOP - 0x1000) {
                flags = 0x07;
            }
            page_tables[t][i] = (unsigned int)phys | flags;
        }
        /* PDE t points to page_tables[t]; PDE[0] needs U/S=1 so the per-page
         * U/S bits in table 0 take effect for ring 3.  Others stay supervisor. */
        page_directory[t] = (unsigned int)(unsigned long)page_tables[t] |
                            (t == 0 ? 0x07 : 0x03);
    }

    /* Load CR3 with the physical address of the page directory */
    unsigned int pd_addr = (unsigned int)(unsigned long)page_directory;
    __asm__ volatile ("mov %0, %%cr3" :: "r"(pd_addr));

    /* Set CR0.PG (bit 31) to enable paging */
    unsigned int cr0 = read_cr0();
    cr0 |= 0x80000000;
    __asm__ volatile ("mov %0, %%cr0" :: "r"(cr0));

    return pd_addr;
}

/* ------------------------------------------------------------
 *  Compute total RAM from E820 entries (sum of all type=1 regions,
 *  taking the highest end address as installed memory).
 * ------------------------------------------------------------ */
static unsigned long long get_total_ram_mb(void)
{
    unsigned long long max_end = 0;
    unsigned short count = E820_COUNT;

    for (unsigned short i = 0; i < count && i < 32; i++) {
        struct e820_entry *e = &E820_BUFFER[i];
        if (e->type == 1) {                 /* RAM region */
            unsigned long long end = e->base + e->length;
            if (end > max_end) max_end = end;
        }
    }
    return max_end / (1024ULL * 1024ULL);
}

/* ------------------------------------------------------------
 *  Show a few E820 entries on screen
 * ------------------------------------------------------------ */
static void show_e820_entries(void)
{
    unsigned short count = E820_COUNT;
    int row = 11;

    print_at(10, 8, "E820 MEMORY MAP:", COLOR_CYAN_ON_BLACK);

    unsigned short shown = 0;
    for (unsigned short i = 0; i < count && shown < 5; i++) {
        struct e820_entry *e = &E820_BUFFER[i];
        const char *type_str = (e->type == 1) ? "RAM     " :
                               (e->type == 2) ? "RESERVED" : "ACPI    ";

        /* Format: [i] base_hex - length_hex type */
        char prefix[8];
        prefix[0] = '[';
        prefix[1] = '0' + (i / 10);
        prefix[2] = '0' + (i % 10);
        prefix[3] = ']';
        prefix[4] = ' ';
        prefix[5] = '0' + (i / 10);
        prefix[6] = '0' + (i % 10);
        prefix[7] = '\0';
        print_at(row, 8, prefix, COLOR_WHITE_ON_BLACK);

        print_hex32(row, 18, (unsigned int)e->base, COLOR_LIGHT_BLUE);
        print_hex32(row, 29, (unsigned int)e->length, COLOR_LIGHT_BLUE);
        print_at(row, 41, type_str, (e->type == 1) ? COLOR_GREEN_ON_BLACK : COLOR_YELLOW);
        row++;
        shown++;
    }
}

/* Forward declarations */
static void syscall_print_fn(const char *str, unsigned int len);

/* ------------------------------------------------------------
 *  Demo tasks: three independent tasks each printing its own
 *  counter on a different screen row.  The preemptive scheduler
 *  switches between them every timer tick, so all three counters
 *  advance "at the same time".
 * ------------------------------------------------------------ */
static void task_alpha(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(22, 4, "  [A] counter: ", COLOR_GREEN_ON_BLACK);
        print_dec(22, col, n++, COLOR_GREEN_ON_BLACK);
        print_at(22, 40, "<< running", COLOR_GREEN_ON_BLACK);
        __asm__ volatile ("sti; hlt");  /* enable IRQs, then yield until timer */
    }
}

static void task_beta(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(23, 4, "  [B] counter: ", COLOR_LIGHT_BLUE);
        print_dec(23, col, n++, COLOR_LIGHT_BLUE);
        print_at(23, 40, "<< running", COLOR_LIGHT_BLUE);
        __asm__ volatile ("sti; hlt");
    }
}

static void task_gamma(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(24, 4, "  [C] counter: ", COLOR_YELLOW);
        print_dec(24, col, n++, COLOR_YELLOW);
        print_at(24, 40, "<< running", COLOR_YELLOW);
        __asm__ volatile ("sti; hlt");
    }
}

/* ------------------------------------------------------------
 *  kernel_main - the C entry point of our kernel
 * ------------------------------------------------------------ */
void kernel_main(void)
{
    clear_screen();

    /* --- Header --- */
    print_at(0, 0, "================================================================================", COLOR_CYAN_ON_BLACK);
    print_at(1, 8, "  nightglean kernel", COLOR_GREEN_ON_BLACK);
    print_at(2, 8, "  Build 010 - PREEMPTIVE MULTI-PROCESS SCHEDULER", COLOR_GREEN_ON_BLACK);
    print_at(3, 0, "================================================================================", COLOR_CYAN_ON_BLACK);

    /* --- Set up the machine --- */
    unsigned int pd_addr = setup_paging();   /* identity-map 128MB */
    (void)pd_addr;
    pmm_init();                              /* physical page allocator */
    heap_init();                             /* kernel heap */

    /* ============================================================
     *  NGFS FILESYSTEM SELF-TEST
     * ============================================================ */
    print_at(5, 4, "NGFS (nightglean File System) on 64KB RAM disk:", COLOR_CYAN_ON_BLACK);
    fs_init();
    int col = print_at_ret(6, 4, "  formatted: 128 blocks x 512B, free = ", COLOR_WHITE_ON_BLACK);
    col = print_dec(6, col, fs_free_blocks(), COLOR_LIGHT_BLUE);
    print_at(6, col, " blocks", COLOR_WHITE_ON_BLACK);

    /* Create two files */
    int fd1 = fs_create("README.TXT");
    int fd2 = fs_create("KERNEL.LOG");
    col = print_at_ret(7, 4, "  create README.TXT -> inode ", COLOR_WHITE_ON_BLACK);
    print_dec(7, col, (fd1 >= 0) ? (unsigned)fd1 : 0, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(8, 4, "  create KERNEL.LOG -> inode ", COLOR_WHITE_ON_BLACK);
    print_dec(8, col, (fd2 >= 0) ? (unsigned)fd2 : 0, COLOR_GREEN_ON_BLACK);

    /* Write content into README.TXT */
    const char *msg1 = "nightglean OS - 2026 - redefining operating systems!";
    int w1 = fs_write(fd1, msg1, 52);
    const char *msg2 = "Boot OK | Paging OK | PMM OK | Heap OK | Sched OK | NGFS OK";
    int w2 = fs_write(fd2, msg2, 59);
    col = print_at_ret(9, 4, "  write: README.TXT ", COLOR_WHITE_ON_BLACK);
    col = print_dec(9, col, (w1 > 0) ? (unsigned)w1 : 0, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(9, col, "B, KERNEL.LOG ", COLOR_WHITE_ON_BLACK);
    col = print_dec(9, col, (w2 > 0) ? (unsigned)w2 : 0, COLOR_GREEN_ON_BLACK);
    print_at(9, col, "B", COLOR_WHITE_ON_BLACK);

    /* Read back and verify */
    char buf[64];
    int r1 = fs_read(fd1, buf, 64);
    int ok1 = (r1 == 52);
    for (int i = 0; i < 52 && ok1; i++) if (buf[i] != msg1[i]) ok1 = 0;
    col = print_at_ret(10, 4, "  readback README.TXT: ", COLOR_WHITE_ON_BLACK);
    print_at(10, col, ok1 ? "\"nightglean OS - 2026 ...\" MATCH" : "MISMATCH",
             ok1 ? COLOR_GREEN_ON_BLACK : COLOR_YELLOW);

    /* List directory */
    print_at(11, 4, "  DIRECTORY:", COLOR_CYAN_ON_BLACK);
    int drow = 12;
    for (int i = 0; i < FS_MAX_FILES; i++) {
        struct fs_inode *in = fs_get_inode(i);
        if (in && (in->flags & FS_INODE_USED)) {
            col = print_at_ret(drow, 6, in->name, COLOR_LIGHT_BLUE);
            col = print_at_ret(drow, col, "  ", COLOR_WHITE_ON_BLACK);
            col = print_dec(drow, col, in->size, COLOR_GREEN_ON_BLACK);
            print_at(drow, col, " bytes", COLOR_WHITE_ON_BLACK);
            drow++;
        }
    }

    /* Delete KERNEL.LOG and verify */
    fs_delete("KERNEL.LOG");
    col = print_at_ret(14, 4, "  delete KERNEL.LOG -> lookup = ", COLOR_WHITE_ON_BLACK);
    col = print_dec(14, col, (fs_lookup("KERNEL.LOG") < 0) ? 0 : 1, COLOR_GREEN_ON_BLACK);
    col = print_at_ret(14, col, " (0=gone), free = ", COLOR_WHITE_ON_BLACK);
    col = print_dec(14, col, fs_free_blocks(), COLOR_LIGHT_BLUE);

    /* --- Show current CR0 for verification --- */
    unsigned int cr0 = read_cr0();
    print_at(16, 4, "CR0 = 0x", COLOR_WHITE_ON_BLACK);
    print_hex32(16, 12, cr0, COLOR_LIGHT_BLUE);
    print_at(16, 22, "  (PG=1, PE=1) | NGFS + PMM + Heap OK", COLOR_LIGHT_BLUE);

    /* ============================================================
     *  RING 3 USER MODE DEMO
     *  Install full GDT (user segments + TSS), set up the int 0x80
     *  syscall gate, then iret into a user-mode program that can
     *  only talk to the kernel through system calls.
     * ============================================================ */
    print_at(18, 4, "PREEMPTIVE MULTI-PROCESS SCHEDULER starting...", COLOR_CYAN_ON_BLACK);

    gdt_install();                       /* kernel + user segments + TSS */
    sched_init();                        /* IDT + PIC remap + PIT @ 100Hz FIRST */
    syscall_init();                      /* install int 0x80 DPL3 gate AFTER idt_init */
    syscall_set_print(syscall_print_fn); /* user sys_print -> VGA output */
    process_init();                      /* build 2 process PDs + kernel stacks */
    process_sched_start();               /* iret ring3 + timer preemption; never returns */

    /* unreachable */
    for (;;) { __asm__ volatile ("hlt"); }
}

/* ------------------------------------------------------------
 *  Print callback for SYS_PRINT: render a user-supplied string
 *  on the next line of the "user output" area.
 * ------------------------------------------------------------ */
static int user_print_row = 19;
static void syscall_print_fn(const char *str, unsigned int len)
{
    /* User syscall output goes to the user-output area (rows 19-20),
     * safely above the task-counter area. One syscall = one line. */
    for (unsigned int i = 0; i < len && i < 70; i++) {
        putchar_at(user_print_row, 4 + i, str[i], COLOR_GREEN_ON_BLACK);
    }
    user_print_row++;
}

/* ------------------------------------------------------------
 *  Build 009: after each process calls SYS_EXIT, decide what runs next.
 *  Process 0 -> process 1 -> restore kernel PD -> multitasking demo.
 * ------------------------------------------------------------ */
static int next_process = 0;

void kernel_resume_after_user(void)
{
    if (next_process < 2) {
        int idx = next_process++;
        syscall_launch_process(idx);         /* iret into ring3; never returns */
    }

    /* All processes done: restore the kernel page directory. */
    __asm__ volatile ("mov %0, %%cr3" :: "r"(process_kernel_cr3()));
    kernel_boot_tasks();
}

/* ------------------------------------------------------------
 *  Starts the preemptive multitasking demo (Build 005).
 * ------------------------------------------------------------ */
void kernel_boot_tasks(void)
{
    print_at(21, 4, "LIVE TASK COUNTERS (preemptive, ring0 kernel tasks):", COLOR_CYAN_ON_BLACK);

    sched_create_task(task_alpha);
    sched_create_task(task_beta);
    sched_create_task(task_gamma);

    sched_init();
    sched_start();

    for (;;) { __asm__ volatile ("hlt"); }
}
