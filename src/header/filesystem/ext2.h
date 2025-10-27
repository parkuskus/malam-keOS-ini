#ifndef EXT2_IF2130_H
#define EXT2_IF2130_H

#include <stdint.h>
#include <stdbool.h>

/* ===== Konstanta umum ===== */
#define FS_BLOCK_SIZE          512u
#define FS_MAGIC               0xEF53       /* EXT2 magic (pakai juga sebagai identitas kita) */
#define FS_MAX_FILENAME        32
#define FS_MAX_DIRECT_PTRS     12
#define FS_ROOT_INO            2            /* tradisi linux: 2 untuk root */

/* ===== On-disk Superblock @ LBA 1 (ukuran 512B) ===== */
struct __attribute__((packed)) Ext2Superblock {
    uint16_t magic;               /* FS_MAGIC */
    uint16_t version;             /* 1 */
    uint32_t total_blocks;        /* jumlah block di disk */
    uint32_t total_inodes;        /* jumlah inode */
    uint32_t free_blocks;         /* counter block kosong */
    uint32_t free_inodes;         /* counter inode kosong */
    uint32_t first_data_block;    /* LBA block pertama area data */
    uint32_t inode_table_start;   /* LBA mulai table inode */
    uint32_t block_bitmap_lba;    /* LBA bitmap block */
    uint32_t inode_bitmap_lba;    /* LBA bitmap inode */
    uint32_t inode_size;          /* sizeof(Ext2Inode) */
    uint32_t blocks_per_group;    /* single group: total_blocks - metadata */
    uint32_t inodes_per_group;    /* single group: total_inodes */
    uint8_t  uuid[16];            /* opsional */
    uint8_t  volume_name[16];     /* opsional */
    /* padding agar pas 512B */
    uint8_t  reserved[FS_BLOCK_SIZE - 2 - 2 - (4*10) - 16 - 16];
};

/* ===== Inode (on-disk) ===== */
#define EXT2_S_IFDIR  0x4000
#define EXT2_S_IFREG  0x8000

struct __attribute__((packed)) Ext2Inode {
    uint16_t mode;                  /* tipe + permission (minimal: DIR/REG) */
    uint16_t uid;                   /* 0 */
    uint32_t size;                  /* ukuran file (bytes) */
    uint32_t atime, ctime, mtime;   /* timestamps (boleh 0 dahulu) */
    uint16_t gid;                   /* 0 */
    uint16_t links_count;           /* DIR: biasanya >=2; FILE: >=1 */
    uint32_t blocks;                /* jumlah block data terpakai */
    uint32_t direct[FS_MAX_DIRECT_PTRS]; /* LBA block data langsung */
    uint32_t single_indirect;       /* opsional, 0 dulu */
    uint32_t reserved[3];           /* jaga alignment */
};

/* ===== Directory entry (fixed 64B) ===== */
struct __attribute__((packed)) Ext2DirEntry {
    uint32_t inode;                      /* 0 = slot kosong */
    uint16_t rec_len;                    /* fixed = sizeof(Ext2DirEntry)=64 */
    uint8_t  name_len;                   /* <=32 */
    uint8_t  file_type;                  /* 1=file, 2=dir */
    char     name[FS_MAX_FILENAME];      /* zero-terminated jika <32 */
};

/* ===== API 2.5: Initializer ===== */
/* Cek storage kosong: bandingkan signature di LBA 0. */
bool is_empty_storage(void);

/* Format disk (buat FS baru): tulis signature (LBA0), superblock (LBA1),
   bitmap, inode table, & root dir (ino=2 berisi "." dan ".."). */
bool ext2_format(uint32_t total_blocks, uint32_t total_inodes);

/* Mount FS: load superblock ke RAM & verifikasi. */
bool ext2_mount(void);

/* Wrapper: jika kosong -> format, lalu mount. */
bool initialize_filesystem_ext2(uint32_t total_blocks, uint32_t total_inodes);

#endif /* EXT2_IF2130_H */
