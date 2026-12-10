/* ============================================================
 *  nightglean kernel - C kernel core
 *  Build 005: Preemptive Multitasking (round-robin scheduler)
 *
 *  No standard library. Direct VGA text buffer access at 0xB8000.
 *  VGA text mode: 80 columns x 25 rows, each cell = 2 bytes
 *    byte 0 = ASCII character
 *    byte 1 = attribute (background << 4 | foreground)
 * ============================================================ */

#include "pmm.h"
#include "heap.h"
#include "sched.h"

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
     * Flags 0x03 = Present(1) + ReadWrite(1) */
    for (int t = 0; t < 32; t++) {
        for (int i = 0; i < 1024; i++) {
            unsigned long long phys = (unsigned long long)t * 0x400000ULL + (unsigned long long)i * 4096;
            page_tables[t][i] = (unsigned int)phys | 0x03;
        }
        /* PDE t points to page_tables[t] (physical address = virtual, identity) */
        page_directory[t] = (unsigned int)(unsigned long)page_tables[t] | 0x03;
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
        int col = print_at_ret(10, 4, "  [A] counter: ", COLOR_GREEN_ON_BLACK);
        print_dec(10, col, n++, COLOR_GREEN_ON_BLACK);
        print_at(10, 40, "<< running", COLOR_GREEN_ON_BLACK);
        __asm__ volatile ("sti; hlt");  /* enable IRQs, then yield until timer */
    }
}

static void task_beta(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(11, 4, "  [B] counter: ", COLOR_LIGHT_BLUE);
        print_dec(11, col, n++, COLOR_LIGHT_BLUE);
        print_at(11, 40, "<< running", COLOR_LIGHT_BLUE);
        __asm__ volatile ("sti; hlt");
    }
}

static void task_gamma(void)
{
    unsigned int n = 0;
    for (;;) {
        int col = print_at_ret(12, 4, "  [C] counter: ", COLOR_YELLOW);
        print_dec(12, col, n++, COLOR_YELLOW);
        print_at(12, 40, "<< running", COLOR_YELLOW);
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
    print_at(2, 8, "  Build 005 - PREEMPTIVE MULTITASKING (round-robin)", COLOR_GREEN_ON_BLACK);
    print_at(3, 0, "================================================================================", COLOR_CYAN_ON_BLACK);

    /* --- Set up the machine --- */
    unsigned int pd_addr = setup_paging();   /* identity-map 128MB */
    (void)pd_addr;
    pmm_init();                              /* physical page allocator */
    heap_init();                             /* kernel heap */

    /* --- Static info --- */
    print_at(5, 4, "MEMORY: paging(128MB) + PMM(" , COLOR_WHITE_ON_BLACK);
    int col = 4 + 28;
    col = print_dec(5, col, pmm_total_pages(), COLOR_GREEN_ON_BLACK);
    col = print_at_ret(5, col, " pages) + heap OK", COLOR_WHITE_ON_BLACK);

    print_at(6, 4, "TIMER : PIT @ 100Hz, IRQ0 -> vector 32, PIC remapped", COLOR_WHITE_ON_BLACK);
    print_at(7, 4, "SCHED : round-robin, 3 tasks, preemptive context switch", COLOR_WHITE_ON_BLACK);

    print_at(9, 4, "LIVE TASK COUNTERS (watch all three advance):", COLOR_CYAN_ON_BLACK);

    /* --- Show current CR0 for verification --- */
    unsigned int cr0 = read_cr0();
    print_at(14, 4, "CR0 = 0x", COLOR_WHITE_ON_BLACK);
    print_hex32(14, 12, cr0, COLOR_LIGHT_BLUE);
    print_at(14, 22, "  (PG=1, PE=1)", COLOR_LIGHT_BLUE);

    /* --- Create three tasks --- */
    sched_create_task(task_alpha);
    sched_create_task(task_beta);
    sched_create_task(task_gamma);

    /* --- Initialize scheduler and jump into task 0 (never returns) --- */
    sched_init();
    sched_start();

    /* unreachable */
    for (;;) { __asm__ volatile ("hlt"); }
}
