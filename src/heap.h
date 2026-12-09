/* ============================================================
 *  nightglean kernel - Kernel heap interface
 *  Build 004
 * ============================================================ */
#ifndef NG_HEAP_H
#define NG_HEAP_H

/* Initialize the heap (allocates its first page from PMM). */
void heap_init(void);

/* Allocate `size` bytes, returns 4-byte aligned pointer or 0. */
void *kmalloc(unsigned int size);

/* Free a previously allocated block. */
void kfree(void *ptr);

/* Heap statistics */
unsigned int heap_used_bytes(void);
unsigned int heap_total_bytes(void);

#endif
