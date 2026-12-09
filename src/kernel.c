/* ============================================================
 *  nightglean kernel - C kernel core
 *  Build 003: Physical Memory Detection (E820) + Paging
 *
 *  No standard library. Direct VGA text buffer access at 0xB8000.
 *  VGA text mode: 80 columns x 25 rows, each cell = 2 bytes
 *    byte 0 = ASCII character
 *    byte 1 = attribute (background << 4 | foreground)
 * ============================================================ */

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

/* ------------------------------------------------------------
 *  E820 memory map descriptor (20 bytes, packed)
 *  Filled by the bootloader via INT 15h/E820, stored at 0x8000.
 *  Entry count is a word at 0x8F00.
 * ------------------------------------------------------------ */
struct e820_entry {
    unsigned long long base;    /* 8 bytes: base address */
    unsigned long long length;  /* 8 bytes: region length */
    unsigned int type;          /* 4 bytes: 1=RAM, 2=reserved */
} __attribute__((packed));

#define E820_BUFFER  ((struct e820_entry *)0x8000)
#define E820_COUNT   (*(unsigned short *)0x8F00)

/* ------------------------------------------------------------
 *  Page directory and page table
 *  1024 entries each, 4KB aligned. Identity-map the first 4 MB:
 *  virtual address == physical address for 0x00000000-0x003FFFFF.
 * ------------------------------------------------------------ */
static unsigned int page_directory[1024] __attribute__((aligned(4096)));
static unsigned int page_table[1024]     __attribute__((aligned(4096)));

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
 *  Set up paging: identity-map the first 4 MB
 *  Then load CR3 and set CR0.PG (bit 31).
 * ------------------------------------------------------------ */
static unsigned int setup_paging(void)
{
    /* Zero out both tables */
    for (int i = 0; i < 1024; i++) {
        page_directory[i] = 0;
        page_table[i] = 0;
    }

    /* Build page table: 1024 entries x 4KB = 4MB identity mapping
     * Flags 0x03 = Present(1) + ReadWrite(1) */
    for (int i = 0; i < 1024; i++) {
        page_table[i] = (unsigned int)(i * 4096) | 0x03;
    }

    /* Page directory entry 0 points to page_table (physical address).
     * Since identity mapping, the virtual address == physical address. */
    page_directory[0] = (unsigned int)(unsigned long)page_table | 0x03;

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
    print_at(2, 0, "================================================================================", COLOR_CYAN_ON_BLACK);
    print_at(3, 8, "  nightglean kernel", COLOR_GREEN_ON_BLACK);
    print_at(4, 8, "  Build 003 - PAGING ENABLED + PHYSICAL MEMORY DETECTED", COLOR_GREEN_ON_BLACK);
    print_at(5, 0, "================================================================================", COLOR_CYAN_ON_BLACK);

    /* --- Show E820 memory map (read BEFORE enabling paging) --- */
    show_e820_entries();
    unsigned long long ram_mb = get_total_ram_mb();

    int col = print_at_ret(17, 8, "TOTAL RAM: ", COLOR_WHITE_ON_BLACK);
    col = print_dec(17, col, ram_mb, COLOR_GREEN_ON_BLACK);
    print_at(17, col, " MB", COLOR_GREEN_ON_BLACK);

    print_at(18, 8, "Paging: 4KB pages, identity mapping first 4MB, CR3 loaded.", COLOR_WHITE_ON_BLACK);

    /* --- Enable paging --- */
    unsigned int pd_addr = setup_paging();

    /* --- After paging: verify CR0.PG and CR3 --- */
    unsigned int cr0 = read_cr0();
    unsigned int cr3 = read_cr3();

    print_at(20, 8, "AFTER PAGING ENABLED:", COLOR_CYAN_ON_BLACK);
    print_at(21, 8, "  CR0 = 0x", COLOR_WHITE_ON_BLACK);
    print_hex32(21, 18, cr0, COLOR_LIGHT_BLUE);
    print_at(21, 28, " (PG bit 31 = 1, PE bit 0 = 1)", COLOR_LIGHT_BLUE);

    print_at(22, 8, "  CR3 = 0x", COLOR_WHITE_ON_BLACK);
    print_hex32(22, 18, cr3, COLOR_LIGHT_BLUE);
    print_at(22, 28, " (page directory physical address)", COLOR_LIGHT_BLUE);

    print_at(24, 8, "2026, redefining operating systems.  > _", COLOR_GREEN_ON_BLACK);

    (void)pd_addr;
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
