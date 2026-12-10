/* ============================================================
 *  nightglean kernel - NGFS (nightglean File System)
 *  Build 006
 *
 *  A minimal but real filesystem on a RAM disk:
 *    Block 0      : superblock (magic + block bitmap)
 *    Block 1      : inode table (16 inodes x 32 bytes)
 *    Block 2..127 : data blocks (one block per file)
 *  All metadata is read/written through the block device layer.
 * ============================================================ */
#include "fs.h"
#include "pmm.h"

/* --- minimal string helpers (freestanding, no libc) --- */
static unsigned int strlen8(const char *s)
{
    unsigned int n = 0;
    while (s[n]) n++;
    return n;
}

static int strcmp8(const char *a, const char *b)
{
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static void memcpy8(void *dst, const void *src, unsigned int n)
{
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (unsigned int i = 0; i < n; i++) d[i] = s[i];
}

/* --- RAM disk: 16 physical pages from PMM, treated as contiguous storage --- */
#define RAM_PAGES  (FS_NUM_BLOCKS / (4096 / FS_BLOCK_SIZE))   /* 16 pages */
static unsigned char *ramdisk_pages[RAM_PAGES];

/* --- block device layer: translate block number -> page + offset --- */
static void fs_read_block(unsigned int n, void *buf)
{
    unsigned int per_page = 4096 / FS_BLOCK_SIZE;      /* 8 blocks per page */
    unsigned char *page = ramdisk_pages[n / per_page];
    unsigned int off = (n % per_page) * FS_BLOCK_SIZE;
    memcpy8(buf, page + off, FS_BLOCK_SIZE);
}

static void fs_write_block(unsigned int n, const void *buf)
{
    unsigned int per_page = 4096 / FS_BLOCK_SIZE;
    unsigned char *page = ramdisk_pages[n / per_page];
    unsigned int off = (n % per_page) * FS_BLOCK_SIZE;
    memcpy8(page + off, buf, FS_BLOCK_SIZE);
}

/* --- block bitmap helpers (bit 1 = used) --- */
static int bitmap_test(unsigned char *bm, unsigned int bit)
{
    return (bm[bit >> 3] >> (bit & 7)) & 1;
}
static void bitmap_set(unsigned char *bm, unsigned int bit)
{
    bm[bit >> 3] |= (1u << (bit & 7));
}
static void bitmap_clear(unsigned char *bm, unsigned int bit)
{
    bm[bit >> 3] &= ~(1u << (bit & 7));
}

/* Allocate one free data block; returns block number or 0 on failure. */
static unsigned int block_alloc(struct fs_superblock *sb)
{
    for (unsigned int b = sb->data_start; b < FS_NUM_BLOCKS; b++) {
        if (!bitmap_test(sb->bitmap, b)) {
            bitmap_set(sb->bitmap, b);
            sb->free_blocks--;
            return b;
        }
    }
    return 0;
}

/* Initialize RAM disk and format the filesystem. */
void fs_init(void)
{
    /* Allocate the backing pages from PMM */
    for (unsigned int i = 0; i < RAM_PAGES; i++) {
        ramdisk_pages[i] = (unsigned char *)pmm_alloc_page();
    }

    struct fs_superblock sb;
    for (unsigned int i = 0; i < 512; i++) ((unsigned char *)&sb)[i] = 0;

    sb.magic        = FS_MAGIC;
    sb.version      = FS_VERSION;
    sb.total_blocks = FS_NUM_BLOCKS;
    sb.inode_count  = FS_MAX_FILES;
    sb.data_start   = 2;
    /* Blocks 0 (superblock) and 1 (inode table) are used. */
    bitmap_set(sb.bitmap, 0);
    bitmap_set(sb.bitmap, 1);
    sb.free_blocks  = FS_NUM_BLOCKS - 2;
    fs_write_block(0, &sb);

    /* Zero the whole inode-table block (all inodes start free) */
    unsigned char zeros[512];
    for (unsigned int i = 0; i < 512; i++) zeros[i] = 0;
    fs_write_block(1, zeros);
}

/* Internal: read inode i into out. */
static void read_inode(unsigned int i, struct fs_inode *out)
{
    unsigned char buf[512];
    fs_read_block(1, buf);
    memcpy8(out, buf + i * sizeof(struct fs_inode), sizeof(struct fs_inode));
}

/* Internal: write inode i from in. */
static void write_inode(unsigned int i, const struct fs_inode *in)
{
    unsigned char buf[512];
    fs_read_block(1, buf);
    memcpy8(buf + i * sizeof(struct fs_inode), in, sizeof(struct fs_inode));
    fs_write_block(1, buf);
}

int fs_lookup(const char *name)
{
    struct fs_inode in;
    for (unsigned int i = 0; i < FS_MAX_FILES; i++) {
        read_inode(i, &in);
        if ((in.flags & FS_INODE_USED) && strcmp8(in.name, name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

int fs_create(const char *name)
{
    struct fs_superblock sb;
    fs_read_block(0, &sb);

    if (sb.magic != FS_MAGIC) return -1;
    if (fs_lookup(name) >= 0) return -1;         /* duplicate */

    /* Find a free inode slot */
    for (unsigned int i = 0; i < FS_MAX_FILES; i++) {
        struct fs_inode in;
        read_inode(i, &in);
        if (!(in.flags & FS_INODE_USED)) {
            unsigned int blk = block_alloc(&sb);
            if (!blk) return -1;

            for (unsigned int j = 0; j < sizeof(in); j++) ((unsigned char *)&in)[j] = 0;
            unsigned int len = strlen8(name);
            if (len >= FS_FILENAME_LEN) len = FS_FILENAME_LEN - 1;
            for (unsigned int j = 0; j < len; j++) in.name[j] = name[j];
            in.name[len] = '\0';
            in.size  = 0;
            in.block = blk;
            in.flags = FS_INODE_USED;
            write_inode(i, &in);
            fs_write_block(0, &sb);              /* persist bitmap */
            return (int)i;
        }
    }
    return -1;
}

int fs_write(int fd, const char *data, unsigned int len)
{
    if (fd < 0 || fd >= FS_MAX_FILES) return -1;
    if (len > FS_MAX_FILESIZE) len = FS_MAX_FILESIZE;

    struct fs_inode in;
    read_inode((unsigned int)fd, &in);
    if (!(in.flags & FS_INODE_USED)) return -1;

    unsigned char blockbuf[FS_BLOCK_SIZE];
    for (unsigned int i = 0; i < FS_BLOCK_SIZE; i++) blockbuf[i] = 0;
    for (unsigned int i = 0; i < len; i++) blockbuf[i] = data[i];
    fs_write_block(in.block, blockbuf);

    in.size = len;
    write_inode((unsigned int)fd, &in);
    return (int)len;
}

int fs_read(int fd, char *buf, unsigned int max)
{
    if (fd < 0 || fd >= FS_MAX_FILES) return -1;
    struct fs_inode in;
    read_inode((unsigned int)fd, &in);
    if (!(in.flags & FS_INODE_USED)) return -1;

    unsigned int n = in.size;
    if (n > max) n = max;
    if (n > FS_MAX_FILESIZE) n = FS_MAX_FILESIZE;

    unsigned char blockbuf[FS_BLOCK_SIZE];
    fs_read_block(in.block, blockbuf);
    for (unsigned int i = 0; i < n; i++) buf[i] = blockbuf[i];
    return (int)n;
}

int fs_delete(const char *name)
{
    int fd = fs_lookup(name);
    if (fd < 0) return -1;

    struct fs_superblock sb;
    fs_read_block(0, &sb);

    struct fs_inode in;
    read_inode((unsigned int)fd, &in);
    bitmap_clear(sb.bitmap, in.block);
    sb.free_blocks++;

    for (unsigned int j = 0; j < sizeof(in); j++) ((unsigned char *)&in)[j] = 0;
    write_inode((unsigned int)fd, &in);
    fs_write_block(0, &sb);
    return 0;
}

struct fs_inode *fs_get_inode(int idx)
{
    static struct fs_inode cache;
    if (idx < 0 || idx >= FS_MAX_FILES) return 0;
    read_inode((unsigned int)idx, &cache);
    return &cache;
}

unsigned int fs_free_blocks(void)
{
    struct fs_superblock sb;
    fs_read_block(0, &sb);
    return sb.free_blocks;
}
