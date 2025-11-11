#ifndef EXT2_IF2130_H
#define EXT2_IF2130_H

#include <stdint.h>
#include <stdbool.h>

/* ===== Konstanta umum ===== */
#define FS_BLOCK_SIZE          512u
#define FS_MAGIC               0xEF53
#define FS_MAX_FILENAME        32
#define FS_MAX_DIRECT_PTRS     12
#define FS_ROOT_INO            2

/* File size limits:
 * - Direct blocks: 12 × 512 = 6 KB
 * - Single indirect: 128 × 512 = 64 KB
 * - Total max file size: 6 KB + 64 KB = 70 KB
 * (Indirect block holds 512/4 = 128 pointers)
 */

/* DirEntry file_type */
#define EXT2_FT_REG 1
#define EXT2_FT_DIR 2

/* ===== On-disk Superblock @ LBA 1 (ukuran 512B) ===== */
// ext2.h
struct __attribute__((packed)) Ext2Superblock {
    uint16_t magic;
    uint16_t version;
    uint32_t total_blocks;
    uint32_t total_inodes;
    uint32_t free_blocks;
    uint32_t free_inodes;
    uint32_t first_data_block;
    uint32_t inode_table_start;
    uint32_t block_bitmap_lba;
    uint32_t inode_bitmap_lba;
    uint32_t inode_size;
    uint32_t blocks_per_group;
    uint32_t inodes_per_group;
    uint8_t  uuid[16];
    uint8_t  volume_name[16];
    uint8_t  reserved[FS_BLOCK_SIZE - 2 - 2 - (4*11) - 16 - 16]; // << 11!
};


/* ===== Inode (on-disk) ===== */
#define EXT2_S_IFDIR  0x4000
#define EXT2_S_IFREG  0x8000

struct __attribute__((packed)) Ext2Inode {
    uint16_t mode;
    uint16_t uid;
    uint32_t size;
    uint32_t atime, ctime, mtime;
    uint16_t gid;
    uint16_t links_count;
    uint32_t blocks;
    uint32_t direct[FS_MAX_DIRECT_PTRS];
    uint32_t single_indirect;
    uint32_t reserved[3];
};

/* ===== Directory entry (fixed 64B) ===== */
struct __attribute__((packed)) Ext2DirEntry {
    uint32_t inode;                      /* 0 = slot kosong */
    uint16_t rec_len;                    /* 64 */
    uint8_t  name_len;                   /* <=32 */
    uint8_t  file_type;                  /* EXT2_FT_REG / EXT2_FT_DIR */
    char     name[FS_MAX_FILENAME];
    char     padding[24];                /* Padding to make 64 bytes total */
};

/* ===== API 2.5: Initializer ===== */
bool is_empty_storage(void);
bool ext2_format(uint32_t total_blocks, uint32_t total_inodes);
bool ext2_mount(void);
bool initialize_filesystem_ext2(uint32_t total_blocks, uint32_t total_inodes);

/* ===== API 2.6: CRUD ===== */
bool ext2_create_file(const char *path);
bool ext2_create_dir (const char *path);
bool ext2_write_file (const char *path, const void *buf, uint32_t size, uint32_t offset);
int  ext2_read_file  (const char *path, void *buf, uint32_t size, uint32_t offset);
bool ext2_delete     (const char *path);

/* Debug util (opsional) */
void ext2_list_dir   (const char *path);

// ===== 2.6 DriverRequest-based API (untuk tester buku) =====
struct EXT2DriverRequest {
    void     *buf;
    char     *name;
    uint8_t   name_len;
    uint32_t  parent_inode;   // inode parent (root = 2)
    uint32_t  buffer_size;    // ukuran buffer buf (read/read_directory) atau data (write)
    bool      is_directory;   // untuk write: file(false) / dir(true)
} __attribute__((packed));

int32_t read(struct EXT2DriverRequest *req);
int32_t read_directory(struct EXT2DriverRequest *req);
int32_t write(struct EXT2DriverRequest *req);
int32_t delete(struct EXT2DriverRequest *req);

int resolve_path_to_inode(const char *path);
bool resolve_parent_and_basename(const char *path, uint32_t *parent_out, char *base_out);

#endif /* EXT2_IF2130_H */
