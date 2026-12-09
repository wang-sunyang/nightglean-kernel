/* ============================================================
 *  nightglean kernel - C kernel core
 *  Build 002: Running in 32-bit Protected Mode
 *
 *  No standard library. Direct VGA text buffer access at 0xB8000.
 *  VGA text mode: 80 columns x 25 rows, each cell = 2 bytes
 *    byte 0 = ASCII character
 *    byte 1 = attribute (background << 4 | foreground)
 * ============================================================ */

/* VGA text buffer pointer - 0xB8000 is the hardware mapped address */
static volatile unsigned short *vga = (volatile unsigned short *)0xB8000;

/* Color attributes: high nibble = background, low nibble = foreground */
#define COLOR_GREEN_ON_BLACK  0x0A
#define COLOR_WHITE_ON_BLACK  0x0F
#define COLOR_CYAN_ON_BLACK   0x0B
#define COLOR_LIGHT_BLUE      0x09

/* Screen dimensions */
#define VGA_COLS 80
#define VGA_ROWS 25

/* ------------------------------------------------------------
 *  Put a single character with color at (row, col)
 * ------------------------------------------------------------ */
static void putchar_at(int row, int col, char c, unsigned char color)
{
    int offset = row * VGA_COLS + col;
    vga[offset] = ((unsigned short)color << 8) | (unsigned char)c;
}

/* ------------------------------------------------------------
 *  Print a null-terminated string at (row, col) with color
 * ------------------------------------------------------------ */
static void print_at(int row, int col, const char *str, unsigned char color)
{
    while (*str) {
        putchar_at(row, col++, *str++, color);
    }
}

/* ------------------------------------------------------------
 *  Clear the entire screen (fill with spaces, black on black)
 * ------------------------------------------------------------ */
static void clear_screen(void)
{
    for (int i = 0; i < VGA_COLS * VGA_ROWS; i++) {
        vga[i] = (0x00 << 8) | ' ';
    }
}

/* ------------------------------------------------------------
 *  Read CR0 register to prove we are in Protected Mode
 *  (PE bit = bit 0 should be 1)
 * ------------------------------------------------------------ */
static unsigned int read_cr0(void)
{
    unsigned int cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    return cr0;
}

/* ------------------------------------------------------------
 *  kernel_main - the C entry point of our kernel
 * ------------------------------------------------------------ */
void kernel_main(void)
{
    clear_screen();

    print_at(5, 18, "================================================", COLOR_CYAN_ON_BLACK);
    print_at(6, 18, "  nightglean kernel", COLOR_GREEN_ON_BLACK);
    print_at(7, 18, "  Build 002 - PROTECTED MODE ACTIVATED", COLOR_GREEN_ON_BLACK);
    print_at(8, 18, "================================================", COLOR_CYAN_ON_BLACK);

    print_at(10, 18, "  CPU is now running in 32-bit protected mode.", COLOR_WHITE_ON_BLACK);
    print_at(11, 18, "  C kernel is executing - no BIOS, no stdlib.", COLOR_WHITE_ON_BLACK);

    /* 显示 CR0 的值来证明 PE 位已置 1 */
    unsigned int cr0 = read_cr0();
    char pe_status[64];
    /* 手动构造字符串：CR0 = 0x........ PE=1 */
    const char hex[] = "0123456789ABCDEF";
    int idx = 0;
    const char prefix[] = "  CR0 = 0x";
    for (int i = 0; prefix[i]; i++) pe_status[idx++] = prefix[i];
    for (int shift = 28; shift >= 0; shift -= 4) {
        pe_status[idx++] = hex[(cr0 >> shift) & 0xF];
    }
    const char suffix[] = "  (PE bit = 1 => Protected Mode)";
    for (int i = 0; suffix[i]; i++) pe_status[idx++] = suffix[i];
    pe_status[idx] = '\0';
    print_at(13, 18, pe_status, COLOR_LIGHT_BLUE);

    print_at(16, 18, "  2026, redefining operating systems.", COLOR_GREEN_ON_BLACK);
    print_at(18, 18, "  > _", COLOR_WHITE_ON_BLACK);

    /* 永久挂起 */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}
