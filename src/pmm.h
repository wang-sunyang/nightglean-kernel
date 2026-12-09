/* ============================================================
 *  nightglean kernel - Physical Memory Manager interface
 *  Build 004
 * ============================================================ */
#ifndef NG_PMM_H
#define NG_PMM_H

/* E820 memory map descriptor (20 bytes, packed) */
struct e820_entry {
    unsigned long long base;
    unsigned long long length;
    unsigned int type;          /* 1 = RAM, 2 = reserved, 3 = ACPI */
} __attribute__((packed));

/* E820 data written by the bootloader */
#define E820_BUFFER  ((struct e820_entry *)0x8000)
#define E820_COUNT   (*(unsigned short *)0x8F00)

#define PAGE_SIZE    4096
#define MAX_PAGES    32768       /* manage up to 128 MB (32768 * 4KB) */

/* Initialize PMM from E820 map. Must be called after paging is set up. */
void pmm_init(void);

/* Allocate / free a single 4KB physical page. Returns physical address or 0. */
void  *pmm_alloc_page(void);
void   pmm_free_page(void *addr);

/* Statistics */
unsigned int pmm_total_pages(void);
unsigned int pmm_free_pages(void);
unsigned int pmm_used_pages(void);

#endif
