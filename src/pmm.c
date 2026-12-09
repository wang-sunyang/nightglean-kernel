/* ============================================================
 *  nightglean kernel - Physical Memory Manager
 *  Build 004
 *
 *  Bitmap-based page frame allocator.
 *  Bit = 1 -> page is used/reserved, bit = 0 -> page is free.
 *  All RAM regions from E820 are initially marked free, then
 *  the kernel image and low 1MB are marked used.
 * ============================================================ */
#include "pmm.h"

/* Kernel end symbol provided by linker.ld (4KB-aligned). */
extern unsigned char _kernel_end[];

/* Bitmap: one bit per physical page. MAX_PAGES/8 = 4096 bytes = 1 page. */
static unsigned char page_bitmap[MAX_PAGES / 8];
static unsigned int total_pages = 0;
static unsigned int free_pages  = 0;
static unsigned int used_pages  = 0;

/* --- bitmap helpers --- */
static void bitmap_set(unsigned int p)    { page_bitmap[p >> 3] |=  (1u << (p & 7)); }
static void bitmap_clear(unsigned int p)  { page_bitmap[p >> 3] &= ~(1u << (p & 7)); }
static int  bitmap_test(unsigned int p)   { return (page_bitmap[p >> 3] >> (p & 7)) & 1; }

/* Mark one physical address's page as used */
static void mark_used_page(unsigned long long addr)
{
    unsigned int p = (unsigned int)(addr / PAGE_SIZE);
    if (p < MAX_PAGES && !bitmap_test(p)) {
        bitmap_set(p);
        free_pages--;
        used_pages++;
    }
}

void pmm_init(void)
{
    /* Initially mark every page as used (non-RAM included). */
    for (unsigned int i = 0; i < MAX_PAGES / 8; i++) {
        page_bitmap[i] = 0xFF;
    }
    total_pages = 0;
    free_pages  = 0;
    used_pages  = 0;

    /* Walk E820: for each RAM region, mark its pages as free. */
    unsigned short count = E820_COUNT;
    for (unsigned short i = 0; i < count && i < 32; i++) {
        struct e820_entry *e = &E820_BUFFER[i];
        if (e->type != 1) continue;             /* only RAM */

        /* Round base up and end down to page boundaries. */
        unsigned long long base = (e->base + PAGE_SIZE - 1) & ~((unsigned long long)PAGE_SIZE - 1);
        unsigned long long end  = e->base + e->length;

        for (unsigned long long a = base; a + PAGE_SIZE <= end; a += PAGE_SIZE) {
            unsigned int p = (unsigned int)(a / PAGE_SIZE);
            if (p >= MAX_PAGES) break;
            if (bitmap_test(p)) {                /* was used/non-existent -> now free */
                bitmap_clear(p);
                free_pages++;
                if (used_pages) used_pages--;
            }
            total_pages++;
        }
    }

    /* Reserve the low 1 MB (BIOS, bootloader, real-mode IVT, etc.).
     * Mark pages 0..255 as used regardless of their E820 type. */
    for (unsigned int p = 0; p < 256 && p < MAX_PAGES; p++) {
        if (!bitmap_test(p)) {
            bitmap_set(p);
            free_pages--;
            used_pages++;
        }
    }

    /* Reserve the kernel image: 0x10000 up to _kernel_end. */
    unsigned long long kstart = 0x10000;
    unsigned long long kend   = (unsigned long long)(unsigned long)_kernel_end;
    for (unsigned long long a = kstart; a < kend; a += PAGE_SIZE) {
        mark_used_page(a);
    }

    /* Reserve the page bitmap itself (it lives inside the kernel .bss,
     * already covered above, but be explicit for safety). */
}

void *pmm_alloc_page(void)
{
    /* Find the first free page (skip page 0 to avoid NULL ambiguity). */
    for (unsigned int p = 1; p < MAX_PAGES; p++) {
        if (!bitmap_test(p)) {
            bitmap_set(p);
            free_pages--;
            used_pages++;
            return (void *)(unsigned long)(p * PAGE_SIZE);
        }
    }
    return 0;   /* out of memory */
}

void pmm_free_page(void *addr)
{
    unsigned long a = (unsigned long)addr;
    unsigned int p = (unsigned int)(a / PAGE_SIZE);
    if (p == 0 || p >= MAX_PAGES) return;
    if (bitmap_test(p)) {
        bitmap_clear(p);
        free_pages++;
        used_pages--;
    }
}

unsigned int pmm_total_pages(void) { return total_pages; }
unsigned int pmm_free_pages(void)  { return free_pages; }
unsigned int pmm_used_pages(void)  { return used_pages; }
