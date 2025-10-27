#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include <stdint.h>
#include <stdbool.h>

/* ====== String/memory helpers (no-libc) ====== */
static void *memset_local(void *dst, int v, uint32_t n) {
    uint8_t *d = (uint8_t*)dst;
    for (uint32_t i=0;i<n;i++) d[i] = (uint8_t)v;
    return dst;
}
static void *memcpy_local(void *dst, const void *src, uint32_t n) {
    uint8_t *d = (uint8_t*)dst; const uint8_t *s = (const uint8_t*)src;
    for (uint32_t i=0;i<n;i++) d[i] = s[i];
    return dst;
}
static int strcmp_local(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static char *strcpy_local(char *dst, const char *src) {
    char *d=dst; while ((*d++ = *src++)); return dst;
}

/* ====== Disk block I/O wrapper ====== */
static bool read_block(uint32_t lba, void *buf) {
    return disk_read_blocks(buf, lba, 1);
}
static bool write_block(uint32_t lba, const void *buf) {
    return disk_write_blocks(buf, lba, 1);
}

/* ====== FS signature @ LBA 0 ====== */
static const uint8_t FS_SIGNATURE[8] = { 'I','F','2','1','3','0','F','S' };

bool is_empty_storage(void) {
    uint8_t blk[FS_BLOCK_SIZE];
    if (!read_block(0, blk)) return true; /* kalau gagal baca, anggap kosong */
    /* bandingkan 8 byte awal */
    for (int i=0;i<8;i++) if (blk[i] != FS_SIGNATURE[i]) return true;
    return false;
}

/* ====== Superblock state (cache di RAM) ====== */
static struct Ext2Superblock g_sb;

/* ====== Helpers ====== */
static void zero_block(uint32_t lba) {
    uint8_t z[FS_BLOCK_SIZE]; memset_local(z, 0, sizeof z);
    write_block(lba, z);
}

/* bitmap set/clear/test dalam 1 blok bitmap (512B = 4096 bit) */
static void bitmap_set(uint8_t *bm, uint32_t idx)   { bm[idx>>3] |=  (uint8_t)(1u << (idx & 7)); }
static void bitmap_clear(uint8_t *bm, uint32_t idx) { bm[idx>>3] &= ~(uint8_t)(1u << (idx & 7)); }
static bool bitmap_test(const uint8_t *bm, uint32_t idx) { return (bm[idx>>3] & (1u << (idx & 7))) != 0; }

/* Hitung jumlah blok inode table (pembulatan ke atas) */
static uint32_t inode_table_blocks(uint32_t total_inodes) {
    uint32_t bytes = total_inodes * (uint32_t)sizeof(struct Ext2Inode);
    return (bytes + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;
}

/* lokasi blok yang menyimpan inode ke-ino (base= g_sb.inode_table_start) */
static void inode_block_and_offset(uint32_t ino, uint32_t *out_lba, uint32_t *out_off) {
    uint32_t byte_off = (ino - 1) * (uint32_t)sizeof(struct Ext2Inode);
    *out_lba = g_sb.inode_table_start + (byte_off / FS_BLOCK_SIZE);
    *out_off = byte_off % FS_BLOCK_SIZE;
}

static bool load_inode(uint32_t ino, struct Ext2Inode *out) {
    uint32_t lba, off; inode_block_and_offset(ino, &lba, &off);
    uint8_t blk[FS_BLOCK_SIZE];
    if (!read_block(lba, blk)) return false;
    memcpy_local(out, blk + off, sizeof(*out));
    return true;
}

static bool store_inode(uint32_t ino, const struct Ext2Inode *in) {
    uint32_t lba, off; inode_block_and_offset(ino, &lba, &off);
    uint8_t blk[FS_BLOCK_SIZE];
    if (!read_block(lba, blk)) return false;
    memcpy_local(blk + off, in, sizeof(*in));
    return write_block(lba, blk);
}

/* ====== Format filesystem (create_ext2) ======
   Layout single-group sederhana:
   LBA 0 : signature
   LBA 1 : superblock
   LBA 2 : block bitmap
   LBA 3 : inode bitmap
   LBA 4..(4+T-1) : inode table (T = ceil(inodes * sizeof(inode) / 512))
   LBA first_data_block = 4 + T
   Sisanya: data blocks
*/
bool ext2_format(uint32_t total_blocks, uint32_t total_inodes) {
    /* 1) Tulis signature di LBA 0 */
    {
        uint8_t boot[FS_BLOCK_SIZE]; memset_local(boot, 0, sizeof boot);
        memcpy_local(boot, FS_SIGNATURE, sizeof FS_SIGNATURE);
        if (!write_block(0, boot)) return false;
    }

    /* 2) Siapkan superblock (LBA 1) */
    memset_local(&g_sb, 0, sizeof g_sb);
    g_sb.magic            = FS_MAGIC;
    g_sb.version          = 1;
    g_sb.total_blocks     = total_blocks;
    g_sb.total_inodes     = total_inodes;
    g_sb.inode_size       = (uint32_t)sizeof(struct Ext2Inode);
    g_sb.block_bitmap_lba = 2;
    g_sb.inode_bitmap_lba = 3;

    uint32_t itbl_blks    = inode_table_blocks(total_inodes);
    g_sb.inode_table_start= 4;
    g_sb.first_data_block = g_sb.inode_table_start + itbl_blks;

    g_sb.blocks_per_group = total_blocks; /* single group */
    g_sb.inodes_per_group = total_inodes;

    /* tulis superblock awal */
    {
        uint8_t sbblk[FS_BLOCK_SIZE]; memset_local(sbblk, 0, sizeof sbblk);
        memcpy_local(sbblk, &g_sb, sizeof g_sb);
        if (!write_block(1, sbblk)) return false;
    }

    /* 3) Nolkan bitmap & inode table */
    zero_block(g_sb.block_bitmap_lba);
    zero_block(g_sb.inode_bitmap_lba);
    for (uint32_t i=0;i<itbl_blks;i++) zero_block(g_sb.inode_table_start + i);

    /* 4) Tandai block metadata terpakai di block bitmap */
    uint8_t bbm[FS_BLOCK_SIZE]; memset_local(bbm, 0, sizeof bbm);
    for (uint32_t l=0; l<g_sb.first_data_block; l++) bitmap_set(bbm, l);

    /* Root dir butuh 1 data block pertama di area data */
    uint32_t root_data_lba = g_sb.first_data_block;
    bitmap_set(bbm, root_data_lba);                     /* tandai dipakai */
    if (!write_block(g_sb.block_bitmap_lba, bbm)) return false;

    /* Update counter free blocks */
    g_sb.free_blocks = g_sb.total_blocks - (g_sb.first_data_block + 1); /* +1 root data */

    /* 5) Tandai inode root (ino=2) di inode bitmap */
    uint8_t ibm[FS_BLOCK_SIZE]; memset_local(ibm, 0, sizeof ibm);
    /* reserve inode 1 & 2 (1 bisa dianggap reserved; 2 = root) */
    bitmap_set(ibm, 1); /* ino=2 -> bit index 1 (kalau starting dari 1) */
    if (!write_block(g_sb.inode_bitmap_lba, ibm)) return false;

    g_sb.free_inodes = (g_sb.total_inodes > 2) ? (g_sb.total_inodes - 2) : 0;

    /* 6) Tulis ulang superblock dengan counters mutakhir */
    {
        uint8_t sbblk[FS_BLOCK_SIZE]; memset_local(sbblk, 0, sizeof sbblk);
        memcpy_local(sbblk, &g_sb, sizeof g_sb);
        if (!write_block(1, sbblk)) return false;
    }

    /* 7) Buat inode root dir (ino=2) */
    struct Ext2Inode root; memset_local(&root, 0, sizeof root);
    root.mode        = EXT2_S_IFDIR;
    root.links_count = 2; /* "." & ".." */
    root.size        = FS_BLOCK_SIZE; /* satu blok tabel dir */
    root.blocks      = 1;
    root.direct[0]   = root_data_lba;

    if (!store_inode(FS_ROOT_INO, &root)) return false;

    /* 8) Isi block data root dengan 2 entry: "." dan ".." */
    struct Ext2DirEntry ents[FS_BLOCK_SIZE / sizeof(struct Ext2DirEntry)];
    memset_local(ents, 0, sizeof ents);

    ents[0].inode     = FS_ROOT_INO;
    ents[0].rec_len   = (uint16_t)sizeof(struct Ext2DirEntry);
    ents[0].name_len  = 1;
    ents[0].file_type = 2; /* dir */
    strcpy_local(ents[0].name, ".");

    ents[1].inode     = FS_ROOT_INO;
    ents[1].rec_len   = (uint16_t)sizeof(struct Ext2DirEntry);
    ents[1].name_len  = 2;
    ents[1].file_type = 2;
    strcpy_local(ents[1].name, "..");

    if (!write_block(root_data_lba, ents)) return false;

    return true;
}

/* ====== Mount: load superblock @ LBA 1 ====== */
bool ext2_mount(void) {
    uint8_t blk[FS_BLOCK_SIZE];
    if (!read_block(1, blk)) return false;
    memcpy_local(&g_sb, blk, sizeof g_sb);
    if (g_sb.magic != FS_MAGIC) return false;
    if (g_sb.inode_size != sizeof(struct Ext2Inode)) return false;
    return true;
}

/* ====== Initialize: jika kosong -> format, lalu mount ====== */
bool initialize_filesystem_ext2(uint32_t total_blocks, uint32_t total_inodes) {
    if (is_empty_storage()) {
        if (!ext2_format(total_blocks, total_inodes)) return false;
    }
    return ext2_mount();
}
