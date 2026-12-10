/* ============================================================
 *  nightglean kernel - NGFS (nightglean File System) interface
 *  Build 006
 * ============================================================ */
#ifndef NG_FS_H
#define NG_FS_H

#define FS_BLOCK_SIZE    512
#define FS_NUM_BLOCKS    128         /* 128 blocks x 512B = 64 KB RAM disk */
#define FS_MAX_FILES     16
#define FS_FILENAME_LEN  11
#define FS_MAX_FILESIZE  FS_BLOCK_SIZE

#define FS_MAGIC         0x4E474653  /* "NGFS" */
#define FS_VERSION       1

/* Flags in inode */
#define FS_INODE_USED    0x1
#define FS_INODE_DIR     0x2

/* Superblock occupies block 0 (512 bytes) */
struct fs_superblock {
    unsigned int magic;
    unsigned int version;
    unsigned int total_blocks;
    unsigned int inode_count;
    unsigned int data_start;
    unsigned int free_blocks;
    unsigned char bitmap[16];        /* 128 bits -> one bit per block */
    unsigned char reserved[472];
} __attribute__((packed));

/* One inode = 32 bytes; 16 inodes = 512 bytes = one block (block 1) */
struct fs_inode {
    char         name[FS_FILENAME_LEN];
    unsigned int size;
    unsigned int block;
    unsigned int flags;
    unsigned char reserved[9];
} __attribute__((packed));

/* Initialize RAM disk (allocate pages from PMM) and format NGFS. */
void fs_init(void);

/* Create a file. Returns inode index (0..FS_MAX_FILES-1) or -1 on failure. */
int  fs_create(const char *name);

/* Write len bytes (<= FS_MAX_FILESIZE) into file. Returns bytes written or -1. */
int  fs_write(int fd, const char *data, unsigned int len);

/* Read up to max bytes from file. Returns bytes read or -1. */
int  fs_read(int fd, char *buf, unsigned int max);

/* Delete a file by name. Returns 0 on success, -1 on failure. */
int  fs_delete(const char *name);

/* Look up a file by name. Returns inode index or -1. */
int  fs_lookup(const char *name);

/* Accessors for listing */
struct fs_inode *fs_get_inode(int idx);
unsigned int fs_free_blocks(void);

#endif
