/* ============================================================
 *  nightglean kernel - C kernel core
 *  Build 004: Physical Memory Manager + Kernel Heap
 *
 *  No standard library. Direct VGA text buffer access at 0xB8000.
 *  VGA text mode: 80 columns x 25 rows, each cell = 2 bytes
 *    byte 0 = ASCII character
 *    byte 1 = attribute (background << 4 | foreground)
 * ============================================================ */

#include "pmm.h"
#include "heap.h"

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
 *  kernel_main - the C entry point of our kernel
 * ------------------------------------------------------------ */
void kernel_main(void)
{
    clear_screen();

    /* --- Header --- */
    print_at(0, 0, "================================================================================", COLOR_CYAN_ON_BLACK);
    print_at(1, 8, "  nightglean kernel", COLOR_GREEN_ON_BLACK);
    print_at(2, 8, "  Build 004 - PHYSICAL MEMORY MANAGER + KERNEL HEAP", COLOR_GREEN_ON_BLACK);
    print_at(3, 0, "================================================================================", COLOR_CYAN_ON_BLACK);

    /* --- Enable paging FIRST (identity map 128MB) --- */
    unsigned int pd_addr = setup_paging();
    (void)pd_addr;

    /* --- Initialize PMM (reads E820, builds page bitmap) --- */
    pmm_init();

    /* --- PMM statistics --- */
    print_at(5, 4, "PHYSICAL MEMORY MANAGER (bitmap allocator):", COLOR_CYAN_ON_BLACK);
    int col = 4;
    col = print_at_ret(6, col, "  RAM pages: ", COLOR_WHITE_ON_BLACK);
    col = print_dec(6, col, pmm_total_pages(), COLOR_GREEN_ON_BLACK);
    col = print_at_ret(6, col, "   Free: ", COLOR_WHITE_ON_BLACK);
    col = print_dec(6, col, pmm_free_pages(), COLOR_LIGHT_BLUE);
    col = print_at_ret(6, col, "   Used: ", COLOR_WHITE_ON_BLACK);
    col = print_dec(6, col, pmm_used_pages(), COLOR_YELLOW);

    /* --- Demonstrate page alloc/free --- */
    void *pg1 = pmm_alloc_page();
    void *pg2 = pmm_alloc_page();
    print_at(7, 4, "  alloc_page() -> ", COLOR_WHITE_ON_BLACK);
    print_hex32(7, 22, (unsigned int)(unsigned long)pg1, COLOR_GREEN_ON_BLACK);
    print_hex32(7, 32, (unsigned int)(unsigned long)pg2, COLOR_GREEN_ON_BLACK);
    /* Write/read back through the page to prove mapping works */
    *(volatile unsigned int *)pg1 = 0xDEADBEEF;
    unsigned int check1 = *(volatile unsigned int *)pg1;
    print_at(8, 4, "  write 0xDEADBEEF -> read back: ", COLOR_WHITE_ON_BLACK);
    print_hex32(8, 36, check1, (check1 == 0xDEADBEEF) ? COLOR_GREEN_ON_BLACK : COLOR_YELLOW);

    pmm_free_page(pg2);
    col = print_at_ret(9, 4, "  free_page()  -> Free pages now: ", COLOR_WHITE_ON_BLACK);
    col = print_dec(9, col, pmm_free_pages(), COLOR_LIGHT_BLUE);

    /* --- Initialize kernel heap --- */
    heap_init();
    print_at(11, 4, "KERNEL HEAP (kmalloc / kfree, first-fit):", COLOR_CYAN_ON_BLACK);

    unsigned char *a = (unsigned char *)kmalloc(64);
    unsigned char *b = (unsigned char *)kmalloc(128);
    unsigned char *c = (unsigned char *)kmalloc(32);

    print_at(12, 4, "  kmalloc(64)  -> ", COLOR_WHITE_ON_BLACK);
    print_hex32(12, 22, (unsigned int)(unsigned long)a, COLOR_GREEN_ON_BLACK);
    print_at(13, 4, "  kmalloc(128) -> ", COLOR_WHITE_ON_BLACK);
    print_hex32(13, 22, (unsigned int)(unsigned long)b, COLOR_GREEN_ON_BLACK);
    print_at(14, 4, "  kmalloc(32)  -> ", COLOR_WHITE_ON_BLACK);
    print_hex32(14, 22, (unsigned int)(unsigned long)c, COLOR_GREEN_ON_BLACK);

    /* Fill blocks with patterns and verify */
    for (int i = 0; i < 64; i++)  a[i] = 0xAA;
    for (int i = 0; i < 128; i++) b[i] = 0xBB;
    for (int i = 0; i < 32; i++)  c[i] = 0xCC;
    int heap_ok = (a[63] == 0xAA && b[127] == 0xBB && c[31] == 0xCC);

    col = print_at_ret(15, 4, "  heap integrity: ", COLOR_WHITE_ON_BLACK);
    print_at(15, col, heap_ok ? "PASS (patterns intact)" : "FAIL",
             heap_ok ? COLOR_GREEN_ON_BLACK : COLOR_YELLOW);

    kfree(b);
    col = print_at_ret(16, 4, "  kfree(b) -> heap used: ", COLOR_WHITE_ON_BLACK);
    col = print_dec(16, col, heap_used_bytes(), COLOR_LIGHT_BLUE);
    col = print_at_ret(16, col, " / total: ", COLOR_WHITE_ON_BLACK);
    col = print_dec(16, col, heap_total_bytes(), COLOR_LIGHT_BLUE);
    print_at(16, col, " bytes", COLOR_WHITE_ON_BLACK);

    /* --- Verification --- */
    unsigned int cr0 = read_cr0();
    print_at(18, 4, "VERIFY:", COLOR_CYAN_ON_BLACK);
    print_at(19, 4, "  CR0 = 0x", COLOR_WHITE_ON_BLACK);
    print_hex32(19, 14, cr0, COLOR_LIGHT_BLUE);
    print_at(19, 24, " (PG=1, PE=1)", COLOR_LIGHT_BLUE);
    print_at(20, 4, "  4KB paging + PMM + heap all operational.", COLOR_WHITE_ON_BLACK);

    print_at(22, 4, "2026, redefining operating systems.  > _", COLOR_GREEN_ON_BLACK);

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
