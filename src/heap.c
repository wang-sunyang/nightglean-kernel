/* ============================================================
 *  nightglean kernel - Kernel heap (kmalloc / kfree)
 *  Build 004
 *
 *  Simple first-fit allocator built on top of PMM pages.
 *  Each block has an 8-byte header:
 *    [ size : 4 bytes ][ flags: 4 bytes ]  then payload.
 *  flag bit 0 = used. Adjacent free blocks are coalesced on free.
 * ============================================================ */
#include "heap.h"
#include "pmm.h"

struct block_header {
    unsigned int size;      /* payload size in bytes */
    unsigned int flags;     /* bit 0 = allocated */
};
#define BLOCK_USED    0x1
#define HEADER_SIZE   sizeof(struct block_header)
#define ALIGN4(x)     (((x) + 3) & ~3u)

static unsigned int heap_used   = 0;
static unsigned int heap_total  = 0;

/* The block table tracks every heap block (one entry per split/grown block).
 * Fixed-size table keeps the allocator simple and predictable. */
#define MAX_HEAP_PAGES 256
static struct block_header *heap_blocks[MAX_HEAP_PAGES];
static unsigned int heap_block_count = 0;

void heap_init(void)
{
    /* Allocate the first heap page. */
    void *page = pmm_alloc_page();
    if (!page) return;

    struct block_header *h = (struct block_header *)page;
    h->size  = PAGE_SIZE - HEADER_SIZE;
    h->flags = 0;
    heap_blocks[0] = h;
    heap_block_count = 1;
    heap_total = PAGE_SIZE;
    heap_used  = 0;
}

void *kmalloc(unsigned int size)
{
    size = ALIGN4(size);
    if (size == 0) size = 4;

    /* First-fit: scan existing blocks for a free one big enough. */
    for (unsigned int i = 0; i < heap_block_count; i++) {
        struct block_header *h = heap_blocks[i];
        if (!(h->flags & BLOCK_USED) && h->size >= size) {
            /* Split if remaining space is large enough for a header + 4 bytes */
            if (h->size >= size + HEADER_SIZE + 4) {
                struct block_header *rest =
                    (struct block_header *)((char *)h + HEADER_SIZE + size);
                rest->size  = h->size - size - HEADER_SIZE;
                rest->flags = 0;
                /* Insert rest right after h in the table */
                for (unsigned int j = heap_block_count; j > i + 1; j--) {
                    heap_blocks[j] = heap_blocks[j - 1];
                }
                heap_blocks[i + 1] = rest;
                heap_block_count++;
                h->size = size;
            }
            h->flags |= BLOCK_USED;
            heap_used += h->size;
            return (char *)h + HEADER_SIZE;
        }
    }

    /* No fit: grow the heap by a fresh page and allocate from it. */
    void *page = pmm_alloc_page();
    if (!page) return 0;
    if (heap_block_count >= MAX_HEAP_PAGES) { pmm_free_page(page); return 0; }

    struct block_header *h = (struct block_header *)page;
    h->size  = size;
    h->flags = BLOCK_USED;
    heap_blocks[heap_block_count++] = h;
    heap_total += PAGE_SIZE;
    heap_used  += size;
    return (char *)h + HEADER_SIZE;
}

void kfree(void *ptr)
{
    if (!ptr) return;
    struct block_header *h =
        (struct block_header *)((char *)ptr - HEADER_SIZE);

    if (!(h->flags & BLOCK_USED)) return;    /* double free guard */
    h->flags &= ~BLOCK_USED;
    if (heap_used >= h->size) heap_used -= h->size;

    /* Coalesce adjacent free blocks that live on the same page. */
    for (unsigned int i = 0; i + 1 < heap_block_count; i++) {
        struct block_header *a = heap_blocks[i];
        struct block_header *b = heap_blocks[i + 1];
        if (!(a->flags & BLOCK_USED) && !(b->flags & BLOCK_USED) &&
            ((char *)a + HEADER_SIZE + a->size == (char *)b)) {
            a->size += HEADER_SIZE + b->size;
            for (unsigned int j = i + 1; j + 1 < heap_block_count; j++) {
                heap_blocks[j] = heap_blocks[j + 1];
            }
            heap_block_count--;
        }
    }

    /* If a whole page became free, return it to PMM. */
    for (unsigned int i = 0; i < heap_block_count; i++) {
        struct block_header *h2 = heap_blocks[i];
        if (!(h2->flags & BLOCK_USED) &&
            h2->size == PAGE_SIZE - HEADER_SIZE &&
            ((unsigned long)h2 & (PAGE_SIZE - 1)) == 0) {
            pmm_free_page(h2);
            heap_total -= PAGE_SIZE;
            for (unsigned int j = i; j + 1 < heap_block_count; j++) {
                heap_blocks[j] = heap_blocks[j + 1];
            }
            heap_block_count--;
            break;
        }
    }
}

unsigned int heap_used_bytes(void)  { return heap_used; }
unsigned int heap_total_bytes(void) { return heap_total; }
