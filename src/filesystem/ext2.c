#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "header/text/framebuffer.h"
#include <stdint.h>
#include <stdbool.h>

static inline void dbg_put(char ch, uint8_t attr) {
    volatile uint16_t *vram = (volatile uint16_t*)0xB8000;
    static int dbg_col = 0;
    // taruh di baris 23 (kedua dari bawah), geser kolom terus
    int row = 23;
    int col = (dbg_col++ % 80);
    vram[row*80 + col] = ((uint16_t)attr << 8) | (uint8_t)ch;
}
#define DBG(ch) dbg_put((ch), 0x0E)   // kuning

/* =========================================================
 *  Mini libc (no -lc)
 * ========================================================= */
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
static uint32_t strlen_local(const char *s) {
    uint32_t n=0; while (s[n]) n++; return n;
}
static int strcmp_local(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static char *strcpy_local(char *dst, const char *src) {
    char *d=dst; while ((*d++ = *src++)); return dst;
}

/* =========================================================
 *  Disk I/O wrapper
 * ========================================================= */
static bool read_block(uint32_t lba, void *buf)  { return disk_read_blocks(buf, lba, 1); }
static bool write_block(uint32_t lba, const void *buf) { return disk_write_blocks(buf, lba, 1); }

/* =========================================================
 *  Signature (LBA 0)
 * ========================================================= */
static const uint8_t FS_SIGNATURE[8] = { 'I','F','2','1','3','0','F','S' };

/* =========================================================
 *  Superblock cache
 * ========================================================= */
static struct Ext2Superblock g_sb;

/* Shared buffers to prevent stack overflow - separate buffers to avoid nesting conflicts */
#define ENTRIES_PER_BLOCK (FS_BLOCK_SIZE / sizeof(struct Ext2DirEntry))
static struct Ext2DirEntry g_dir_entry_buffer[ENTRIES_PER_BLOCK];  // 512 bytes - for directory operations
static uint32_t g_indirect_block_buffer[FS_BLOCK_SIZE / sizeof(uint32_t)];  // 512 bytes - for indirect blocks
static uint8_t g_inode_io_buffer[FS_BLOCK_SIZE];  // 512 bytes - for inode read/write ONLY
static uint8_t g_bitmap_buffer[FS_BLOCK_SIZE];    // 512 bytes - for bitmap operations ONLY
static uint8_t g_file_io_buffer[FS_BLOCK_SIZE];   // 512 bytes - for file read/write ONLY
static uint8_t g_general_buffer[FS_BLOCK_SIZE];   // 512 bytes - for misc operations (format, mount, etc)

bool is_empty_storage(void) {
    if (!read_block(0, g_general_buffer)) return true;
    for (int i=0;i<8;i++) if (g_general_buffer[i] != FS_SIGNATURE[i]) return true;
    return false;
}

static bool save_super(void) {
    memset_local(g_general_buffer, 0, FS_BLOCK_SIZE);
    memcpy_local(g_general_buffer, &g_sb, sizeof g_sb);
    return write_block(1, g_general_buffer);
}

/* =========================================================
 *  Bitmap helpers (MULTI-BLOCK)
 * ========================================================= */
/* 1 bitmap block = 512B = 4096 bit */
static inline uint32_t bbm_blocks(void) { return (g_sb.total_blocks + 4095u) / 4096u; }
static inline uint32_t ibm_blocks(void) { return (g_sb.total_inodes + 4095u) / 4096u; }

static inline uint32_t bbm_lba(uint32_t seg) { return g_sb.block_bitmap_lba + seg; }
static inline uint32_t ibm_lba(uint32_t seg) { return g_sb.inode_bitmap_lba + seg; }

static bool bbm_load_seg(uint32_t seg, uint8_t *buf){ return read_block(bbm_lba(seg), buf); }
static bool bbm_save_seg(uint32_t seg, const uint8_t *buf){ return write_block(bbm_lba(seg), buf); }
static bool ibm_load_seg(uint32_t seg, uint8_t *buf){ return read_block(ibm_lba(seg), buf); }
static bool ibm_save_seg(uint32_t seg, const uint8_t *buf){ return write_block(ibm_lba(seg), buf); }

static void bitop_setclr(uint8_t *bm, uint32_t local_bit, bool set){
    uint32_t byte = local_bit >> 3;
    uint32_t bit  = local_bit & 7u;
    if (set) bm[byte] |=  (uint8_t)(1u<<bit);
    else     bm[byte] &= ~(uint8_t)(1u<<bit);
}
static bool bitop_test(const uint8_t *bm, uint32_t local_bit){
    return (bm[local_bit >> 3] & (1u << (local_bit & 7u))) != 0;
}

static uint32_t inode_table_blocks(uint32_t total_inodes) {
    uint32_t bytes = total_inodes * (uint32_t)sizeof(struct Ext2Inode);
    return (bytes + FS_BLOCK_SIZE - 1) / FS_BLOCK_SIZE;
}

static void zero_block(uint32_t lba) {
    uint8_t z[FS_BLOCK_SIZE]; memset_local(z, 0, sizeof z);
    write_block(lba, z);
}

/* Forward declarations for allocator functions */
static bool alloc_block(uint32_t *out_lba);
static bool free_block(uint32_t lba);

/* =========================================================
 *  Inode load/store (linear)
 * ========================================================= */
static void inode_block_and_offset(uint32_t ino, uint32_t *out_lba, uint32_t *out_off) {
    uint32_t byte_off = (ino - 1) * (uint32_t)sizeof(struct Ext2Inode);
    *out_lba = g_sb.inode_table_start + (byte_off / FS_BLOCK_SIZE);
    *out_off = byte_off % FS_BLOCK_SIZE;
}
static bool load_inode(uint32_t ino, struct Ext2Inode *out) {
    uint32_t lba, off; inode_block_and_offset(ino, &lba, &off);
    if (!read_block(lba, g_inode_io_buffer)) return false;
    memcpy_local(out, g_inode_io_buffer + off, sizeof(*out));
    return true;
}
static bool store_inode(uint32_t ino, const struct Ext2Inode *in) {
    uint32_t lba, off; inode_block_and_offset(ino, &lba, &off);
    if (!read_block(lba, g_inode_io_buffer)) return false;
    memcpy_local(g_inode_io_buffer + off, in, sizeof(*in));
    return write_block(lba, g_inode_io_buffer);
}

/* =========================================================
 *  Indirect Block Support
 * ========================================================= */
#define PTRS_PER_BLOCK (FS_BLOCK_SIZE / sizeof(uint32_t))  /* 512 / 4 = 128 pointers */

/* Get the LBA for a given file block index, supporting indirect blocks.
 * Returns 0 if block doesn't exist yet.
 * block_index: logical block number within the file (0, 1, 2, ...)
 */
static uint32_t get_file_block_lba(struct Ext2Inode *inode, uint32_t block_index) {
    /* Direct blocks: 0 to (FS_MAX_DIRECT_PTRS - 1) */
    if (block_index < FS_MAX_DIRECT_PTRS) {
        return inode->direct[block_index];
    }
    
    /* Single indirect blocks: FS_MAX_DIRECT_PTRS to (FS_MAX_DIRECT_PTRS + PTRS_PER_BLOCK - 1) */
    uint32_t indirect_start = FS_MAX_DIRECT_PTRS;
    uint32_t indirect_end = indirect_start + PTRS_PER_BLOCK;
    
    if (block_index < indirect_end) {
        if (inode->single_indirect == 0) return 0;  /* No indirect block allocated */
        
        /* Read the indirect block */
        if (!read_block(inode->single_indirect, g_indirect_block_buffer)) return 0;
        
        uint32_t indirect_index = block_index - indirect_start;
        return g_indirect_block_buffer[indirect_index];
    }
    
    /* Beyond single indirect - not supported yet */
    return 0;
}

/* Allocate and map a block for a given file block index.
 * Returns the LBA of the allocated block, or 0 on failure.
 */
static uint32_t allocate_file_block(struct Ext2Inode *inode, uint32_t block_index) {
    /* Direct blocks */
    if (block_index < FS_MAX_DIRECT_PTRS) {
        if (inode->direct[block_index] != 0) {
            return inode->direct[block_index];  /* Already allocated */
        }
        
        uint32_t lba;
        if (!alloc_block(&lba)) return 0;
        zero_block(lba);
        inode->direct[block_index] = lba;
        inode->blocks++;
        return lba;
    }
    
    /* Single indirect blocks */
    uint32_t indirect_start = FS_MAX_DIRECT_PTRS;
    uint32_t indirect_end = indirect_start + PTRS_PER_BLOCK;
    
    if (block_index < indirect_end) {
        /* Allocate indirect block if not present */
        if (inode->single_indirect == 0) {
            uint32_t ind_lba;
            if (!alloc_block(&ind_lba)) return 0;
            zero_block(ind_lba);
            inode->single_indirect = ind_lba;
            inode->blocks++;
        }
        
        /* Read indirect block */
        if (!read_block(inode->single_indirect, g_indirect_block_buffer)) return 0;
        
        uint32_t indirect_index = block_index - indirect_start;
        
        /* Check if data block already allocated */
        if (g_indirect_block_buffer[indirect_index] != 0) {
            return g_indirect_block_buffer[indirect_index];
        }
        
        /* Allocate new data block */
        uint32_t data_lba;
        if (!alloc_block(&data_lba)) return 0;
        zero_block(data_lba);
        
        /* Update indirect block */
        g_indirect_block_buffer[indirect_index] = data_lba;
        if (!write_block(inode->single_indirect, g_indirect_block_buffer)) return 0;
        
        inode->blocks++;
        return data_lba;
    }
    
    /* Beyond single indirect - not supported */
    return 0;
}

/* =========================================================
 *  Block / Inode allocator (multi-bitmap)
 * ========================================================= */
static bool alloc_block(uint32_t *out_lba){
    uint32_t last_seg = ~0u;
    uint8_t  bm[FS_BLOCK_SIZE];

    for (uint32_t b=g_sb.first_data_block; b<g_sb.total_blocks; b++){
        uint32_t seg = b / 4096u, bit = b % 4096u;
        if (seg != last_seg) {
            if (!bbm_load_seg(seg, bm)) return false;
            last_seg = seg;
        }
        if (!bitop_test(bm, bit)) {
            bitop_setclr(bm, bit, true);
            if (!bbm_save_seg(seg, bm)) return false;
            if (g_sb.free_blocks) g_sb.free_blocks--;
            if (!save_super()) return false;
            zero_block(b);
            *out_lba = b;
            return true;
        }
    }
    return false;
}


static bool free_block(uint32_t lba) {
    if (lba < g_sb.first_data_block || lba >= g_sb.total_blocks) return false;
    uint32_t seg      = lba / 4096u;
    uint32_t localbit = lba % 4096u;

    if (!bbm_load_seg(seg, g_bitmap_buffer)) return false;

    if (!bitop_test(g_bitmap_buffer, localbit)) return true; /* already free */
    bitop_setclr(g_bitmap_buffer, localbit, false);

    if (!bbm_save_seg(seg, g_bitmap_buffer)) return false;
    g_sb.free_blocks++;
    return save_super();
}

static bool alloc_inode(uint32_t *out_ino) {
    /* inode #1,#2 reserved; scan dari 3..total_inodes */
    for (uint32_t ino = 3; ino <= g_sb.total_inodes; ino++) {
        uint32_t bit = ino - 1;
        uint32_t seg = bit / 4096u;
        uint32_t loc = bit % 4096u;

        if (!ibm_load_seg(seg, g_bitmap_buffer)) return false;

        if (!bitop_test(g_bitmap_buffer, loc)) {
            bitop_setclr(g_bitmap_buffer, loc, true);
            if (!ibm_save_seg(seg, g_bitmap_buffer)) return false;

            if (g_sb.free_inodes) g_sb.free_inodes--;
            if (!save_super()) return false;

            *out_ino = ino;
            return true;
        }
    }
    return false; /* habis */
}

static bool free_inode(uint32_t ino) {
    if (ino <= 2 || ino > g_sb.total_inodes) return false;

    uint32_t bit = ino - 1;
    uint32_t seg = bit / 4096u;
    uint32_t loc = bit % 4096u;

    if (!ibm_load_seg(seg, g_bitmap_buffer)) return false;

    if (!bitop_test(g_bitmap_buffer, loc)) return true; /* already free */
    bitop_setclr(g_bitmap_buffer, loc, false);

    if (!ibm_save_seg(seg, g_bitmap_buffer)) return false;
    g_sb.free_inodes++;
    return save_super();
}

/* =========================================================
 *  Directory helpers
 * ========================================================= */
static bool dir_is_empty(uint32_t dir_ino) {
    struct Ext2Inode di;
    if (!load_inode(dir_ino, &di)) return false;
    for (int i=0;i<FS_MAX_DIRECT_PTRS;i++) {
        uint32_t lba = di.direct[i];
        if (!lba) continue;
        if (!read_block(lba, g_dir_entry_buffer)) return false;
        for (uint32_t s=0;s<ENTRIES_PER_BLOCK;s++) {
            if (g_dir_entry_buffer[s].inode == 0) continue;
            /* skip . and .. */
            if ((g_dir_entry_buffer[s].name_len == 1 && g_dir_entry_buffer[s].name[0]=='.') ||
                (g_dir_entry_buffer[s].name_len == 2 && g_dir_entry_buffer[s].name[0]=='.' && g_dir_entry_buffer[s].name[1]=='.'))
                continue;
            return false; /* ada entry lain */
        }
    }
    return true;
}

static int dir_find_entry(uint32_t dir_ino, const char *name, uint32_t name_len,
                          uint32_t *out_lba, uint32_t *out_slot, struct Ext2DirEntry *out_ent)
{
    struct Ext2Inode di;
    if (!load_inode(dir_ino, &di)) return -1;

    for (int i=0;i<FS_MAX_DIRECT_PTRS;i++) {
        uint32_t lba = di.direct[i];
        if (!lba) continue;
        if (!read_block(lba, g_dir_entry_buffer)) return -1;

        for (uint32_t s=0; s<ENTRIES_PER_BLOCK; s++) {
            if (g_dir_entry_buffer[s].inode == 0) continue;
            if (g_dir_entry_buffer[s].name_len == name_len) {
                bool match = true;
                for (uint32_t k=0;k<name_len;k++) {
                    if (g_dir_entry_buffer[s].name[k] != name[k]) { match=false; break; }
                }
                if (match) {
                    if (out_lba)  *out_lba  = lba;
                    if (out_slot) *out_slot = s;
                    if (out_ent)  *out_ent  = g_dir_entry_buffer[s];
                    return (int)g_dir_entry_buffer[s].inode;
                }
            }
        }
    }
    return -1;
}

static bool dir_find_free_slot_or_grow(uint32_t dir_ino, uint32_t *out_lba, uint32_t *out_slot)
{
    struct Ext2Inode di;
    if (!load_inode(dir_ino, &di)) return false;

    /* Cari slot kosong di block yang sudah ada */
    for (int i=0;i<FS_MAX_DIRECT_PTRS;i++) {
        uint32_t lba = di.direct[i];
        if (!lba) continue;
        if (!read_block(lba, g_dir_entry_buffer)) return false;
        for (uint32_t s=0;s<ENTRIES_PER_BLOCK;s++) {
            if (g_dir_entry_buffer[s].inode == 0) {
                if (out_lba)  *out_lba = lba;
                if (out_slot) *out_slot = s;
                return true;
            }
        }
    }

    /* Tidak ada slot kosong -> alok block baru utk dir */
    for (int i=0;i<FS_MAX_DIRECT_PTRS;i++) {
        if (di.direct[i] == 0) {
            uint32_t nlba;
            if (!alloc_block(&nlba)) return false;
            di.direct[i] = nlba;
            di.blocks++;
            if (di.size < di.blocks * FS_BLOCK_SIZE) di.size = di.blocks * FS_BLOCK_SIZE;
            if (!store_inode(dir_ino, &di)) return false;

            memset_local(g_dir_entry_buffer, 0, sizeof(struct Ext2DirEntry) * ENTRIES_PER_BLOCK);
            if (!write_block(nlba, g_dir_entry_buffer)) return false;
            if (out_lba)  *out_lba = nlba;
            if (out_slot) *out_slot = 0;
            return true;
        }
    }
    return false; /* kehabisan direct ptr */
}

static void name_copy_len(char dst[FS_MAX_FILENAME], const char *src, uint8_t len) {
    if (len >= FS_MAX_FILENAME) len = FS_MAX_FILENAME - 1;
    for (uint8_t i = 0; i < len; i++) dst[i] = src[i];
    dst[len] = 0; // pastikan null-terminated di storage
}


static bool dir_add(uint32_t parent_ino,
                    uint32_t child_ino,
                    const char *name,
                    uint8_t name_len,
                    uint8_t file_type)
{
    struct Ext2Inode p;
    if (!load_inode(parent_ino, &p)) return false;
    if ((p.mode & EXT2_S_IFDIR) == 0) return false;

    // coba di blok-blok yang sudah ada
    for (int i = 0; i < FS_MAX_DIRECT_PTRS; i++) {
        uint32_t lba = p.direct[i];
        if (!lba) continue;
        if (!read_block(lba, g_dir_entry_buffer)) return false;

        for (uint32_t s = 0; s < ENTRIES_PER_BLOCK; s++) {
            if (g_dir_entry_buffer[s].inode != 0) continue;

            g_dir_entry_buffer[s].inode     = child_ino;
            g_dir_entry_buffer[s].rec_len   = sizeof(struct Ext2DirEntry);
            g_dir_entry_buffer[s].name_len  = name_len;
            g_dir_entry_buffer[s].file_type = file_type;
            for (uint32_t k = 0; k < FS_MAX_FILENAME; k++) g_dir_entry_buffer[s].name[k] = 0;
            name_copy_len(g_dir_entry_buffer[s].name, name, name_len);

            // Verify the data before write
            
            bool ok = write_block(lba, g_dir_entry_buffer);
            return ok;
        }
    }

    // alok blok baru
    for (int i = 0; i < FS_MAX_DIRECT_PTRS; i++) {
        if (p.direct[i] != 0) continue;

        uint32_t new_lba;
        if (!alloc_block(&new_lba)) return false;

        memset_local(g_dir_entry_buffer, 0, sizeof(struct Ext2DirEntry) * ENTRIES_PER_BLOCK);

        p.direct[i] = new_lba;
        p.blocks   += 1;
        p.size     += FS_BLOCK_SIZE;
        if (!store_inode(parent_ino, &p)) return false;

        g_dir_entry_buffer[0].inode     = child_ino;
        g_dir_entry_buffer[0].rec_len   = sizeof(struct Ext2DirEntry);
        g_dir_entry_buffer[0].name_len  = name_len;
        g_dir_entry_buffer[0].file_type = file_type;
        name_copy_len(g_dir_entry_buffer[0].name, name, name_len);

        return write_block(new_lba, g_dir_entry_buffer);
    }

    return false;
}


static bool dir_remove(uint32_t dir_ino, const char *name, uint8_t name_len)
{
    uint32_t lba, slot; 
    struct Ext2DirEntry ent;
    int ino = dir_find_entry(dir_ino, name, name_len, &lba, &slot, &ent);
    if (ino < 0) return false;

    if (!read_block(lba, g_dir_entry_buffer)) return false;
    g_dir_entry_buffer[slot].inode = 0;
    g_dir_entry_buffer[slot].name_len = 0;
    g_dir_entry_buffer[slot].file_type = 0;
    memset_local(g_dir_entry_buffer[slot].name, 0, FS_MAX_FILENAME);
    return write_block(lba, g_dir_entry_buffer);
}

/* =========================================================
 *  Path resolver (absolute only)
 * ========================================================= */
static bool is_root_path(const char *p) {
    return (p[0]=='/' && p[1]==0);
}

static bool split_parent_basename(const char *path, char *basename /*out*/) {
    int last = -1;
    for (int i=0; path[i]; i++) if (path[i]=='/') last = i;
    if (last < 0) return false;
    int j=0;
    for (int i=last+1; path[i] && j<(int)FS_MAX_FILENAME; i++) basename[j++] = path[i];
    basename[j] = 0;
    return (j>0);
}

static int walk_to_child(uint32_t dir_ino, const char *name, uint32_t name_len) {
    return dir_find_entry(dir_ino, name, name_len, 0,0,0);
}

int resolve_path_to_inode(const char *path) {
    if (!path || path[0] != '/') return -1;
    if (is_root_path(path)) return FS_ROOT_INO;

    struct Ext2Inode cur;
    uint32_t cur_ino = FS_ROOT_INO;
    if (!load_inode(cur_ino, &cur)) return -1;

    uint32_t i=1; /* skip '/' */
    char comp[FS_MAX_FILENAME+1];
    while (path[i]) {
        uint32_t k=0;
        while (path[i] && path[i] != '/' && k<FS_MAX_FILENAME) comp[k++] = path[i++];
        comp[k]=0;
        if (k==0) { if (path[i]=='/') { i++; continue; } break; }

        int child = walk_to_child(cur_ino, comp, k);
        if (child < 0) return -1;
        cur_ino = (uint32_t)child;
        if (!load_inode(cur_ino, &cur)) return -1;

        if (path[i]=='/') {
            i++;
            if ((cur.mode & EXT2_S_IFDIR) == 0) return -1;
        }
    }
    return (int)cur_ino;
}

bool resolve_parent_and_basename(const char *path, uint32_t *parent_out, char *base_out) {
    if (!path || path[0]!='/') return false;
    if (is_root_path(path)) return false;

    char base[FS_MAX_FILENAME+1];
    if (!split_parent_basename(path, base)) return false;

    char parent_path[256];
    int cut=0; while (path[cut]) cut++;
    while (cut>0 && path[cut-1] != '/') cut--;
    if (cut<=0) return false;
    int j=0; for (int i=0;i<cut;i++) { parent_path[j++]=path[i]; }
    if (j==0) parent_path[j++]='/';
    parent_path[j]=0;

    int pino = resolve_path_to_inode(parent_path);
    if (pino < 0) return false;

    for (int x=0; base[x] && x<(int)FS_MAX_FILENAME; x++) base_out[x]=base[x];
    {
        int bl = strlen_local(base);
        if (bl >= (int)FS_MAX_FILENAME) bl = FS_MAX_FILENAME-1;
        base_out[bl] = 0;
    }
    *parent_out = (uint32_t)pino;
    return true;
}

/* =========================================================
 *  2.5: format & mount (initializer)  — MULTI-BITMAP
 * ========================================================= */
bool ext2_format(uint32_t total_blocks, uint32_t total_inodes) {
    /* 1) signature LBA 0 */
    {
        memset_local(g_general_buffer, 0, FS_BLOCK_SIZE);
        memcpy_local(g_general_buffer, FS_SIGNATURE, sizeof FS_SIGNATURE);
        if (!write_block(0, g_general_buffer)) return false;
    }
    /* 2) superblock */
    memset_local(&g_sb, 0, sizeof g_sb);
    g_sb.magic            = FS_MAGIC;
    g_sb.version          = 1;
    g_sb.total_blocks     = total_blocks;
    g_sb.total_inodes     = total_inodes;
    g_sb.inode_size       = (uint32_t)sizeof(struct Ext2Inode);

    /* Layout: [sig][super][BBM...][IBM...][ITBL...][DATA...] */
    g_sb.block_bitmap_lba = 2;
    uint32_t bbm_cnt      = (total_blocks + 4095u) / 4096u;

    g_sb.inode_bitmap_lba = g_sb.block_bitmap_lba + bbm_cnt;
    uint32_t ibm_cnt      = (total_inodes + 4095u) / 4096u;

    g_sb.inode_table_start= g_sb.inode_bitmap_lba + ibm_cnt;
    uint32_t itbl_blks    = inode_table_blocks(total_inodes);

    g_sb.first_data_block = g_sb.inode_table_start + itbl_blks;

    g_sb.blocks_per_group = total_blocks;
    g_sb.inodes_per_group = total_inodes;
    if (!save_super()) return false;

    /* 3) nolkan SEMUA bitmap & inode-table */
    for (uint32_t s=0; s<bbm_cnt; s++) zero_block(g_sb.block_bitmap_lba + s);
    for (uint32_t s=0; s<ibm_cnt; s++) zero_block(g_sb.inode_bitmap_lba + s);
    for (uint32_t i=0; i<itbl_blks; i++) zero_block(g_sb.inode_table_start + i);

    /* 4) tandai metadata terpakai (0..first_data_block-1), alok 1 data block untuk root */
    {
        /* mark metadata blocks */
        uint32_t used_upto = g_sb.first_data_block;     /* exclusive */
        for (uint32_t seg=0; seg<bbm_cnt; seg++) {
            memset_local(g_bitmap_buffer, 0, FS_BLOCK_SIZE);
            uint32_t gstart = seg * 4096u;
            uint32_t gend   = gstart + 4096u; if (gend > used_upto) gend = used_upto;
            for (uint32_t b=gstart; b<gend; b++) {
                uint32_t local = b - gstart;
                bitop_setclr(g_bitmap_buffer, local, true);
            }
            if (!bbm_save_seg(seg, g_bitmap_buffer)) return false;
        }

        /* allocate 1 block for root directory data */
        uint32_t root_data_lba = g_sb.first_data_block;
        {
            uint32_t seg = root_data_lba / 4096u;
            uint32_t loc = root_data_lba % 4096u;
            if (!bbm_load_seg(seg, g_bitmap_buffer)) return false;
            bitop_setclr(g_bitmap_buffer, loc, true);
            if (!bbm_save_seg(seg, g_bitmap_buffer)) return false;
        }

        g_sb.free_blocks = g_sb.total_blocks - (g_sb.first_data_block + 1);
        if (!save_super()) return false;

        /* inode-bitmap: reserve ROOT (ino=2) */
        {
            uint32_t bit = FS_ROOT_INO - 1;
            uint32_t seg = bit / 4096u;
            uint32_t loc = bit % 4096u;
            if (!ibm_load_seg(seg, g_bitmap_buffer)) return false;
            bitop_setclr(g_bitmap_buffer, loc, true);
            if (!ibm_save_seg(seg, g_bitmap_buffer)) return false;

            g_sb.free_inodes = (g_sb.total_inodes > FS_ROOT_INO) ? (g_sb.total_inodes - FS_ROOT_INO) : 0;
            if (!save_super()) return false;
        }

        /* 6) inode root + data '.' '..' */
        struct Ext2Inode root; memset_local(&root, 0, sizeof root);
        root.mode        = EXT2_S_IFDIR;
        root.links_count = 2;
        root.size        = FS_BLOCK_SIZE;
        root.blocks      = 1;
        root.direct[0]   = g_sb.first_data_block;
        if (!store_inode(FS_ROOT_INO, &root)) return false;

        zero_block(root.direct[0]);
        
        memset_local(g_dir_entry_buffer, 0, sizeof(struct Ext2DirEntry) * ENTRIES_PER_BLOCK);
        g_dir_entry_buffer[0].inode     = FS_ROOT_INO;
        g_dir_entry_buffer[0].rec_len   = (uint16_t)sizeof(struct Ext2DirEntry);
        g_dir_entry_buffer[0].name_len  = 1;
        g_dir_entry_buffer[0].file_type = EXT2_FT_DIR;
        strcpy_local(g_dir_entry_buffer[0].name, ".");

        g_dir_entry_buffer[1].inode     = FS_ROOT_INO;
        g_dir_entry_buffer[1].rec_len   = (uint16_t)sizeof(struct Ext2DirEntry);
        g_dir_entry_buffer[1].name_len  = 2;
        g_dir_entry_buffer[1].file_type = EXT2_FT_DIR;
        strcpy_local(g_dir_entry_buffer[1].name, "..");

        if (!write_block(root.direct[0], g_dir_entry_buffer)) return false;
    }

    return true;
}

bool ext2_mount(void) {
    if (!read_block(1, g_general_buffer)) return false;
    memcpy_local(&g_sb, g_general_buffer, sizeof g_sb);
    if (g_sb.magic != FS_MAGIC) return false;
    if (g_sb.inode_size != sizeof(struct Ext2Inode)) return false;
    return true;
}

bool initialize_filesystem_ext2(uint32_t total_blocks, uint32_t total_inodes) {
    if (is_empty_storage()) {
        if (!ext2_format(total_blocks, total_inodes)) return false;
    }
    return ext2_mount();
}

/* =========================================================
 *  2.6: CRUD (path-based)
 * ========================================================= */
// ====== Helpers by inode (tanpa path) ======
static bool ext2_create_dir_at(uint32_t parent, const char *name, uint8_t name_len, uint32_t *out_child_ino) {
    if (!name || name_len==0) return false;

    struct Ext2Inode p; if (!load_inode(parent, &p)) return false;
    if ((p.mode & EXT2_S_IFDIR) == 0) return false;

    if (dir_find_entry(parent, name, name_len, 0,0,0) >= 0) return false;

    uint32_t ino; if (!alloc_inode(&ino)) return false;

    struct Ext2Inode di; memset_local(&di, 0, sizeof di);
    di.mode        = EXT2_S_IFDIR;
    di.links_count = 2;
    di.size        = FS_BLOCK_SIZE;
    di.blocks      = 1;

    uint32_t lba;
    if (!alloc_block(&lba)) { free_inode(ino); return false; }
    di.direct[0] = lba;

    if (!store_inode(ino, &di)) { free_block(lba); free_inode(ino); return false; }

    // isi "." dan ".."
    memset_local(g_dir_entry_buffer, 0, sizeof(struct Ext2DirEntry) * ENTRIES_PER_BLOCK);
    g_dir_entry_buffer[0].inode=ino;     g_dir_entry_buffer[0].rec_len=sizeof(struct Ext2DirEntry);
    g_dir_entry_buffer[0].name_len=1;    g_dir_entry_buffer[0].file_type=EXT2_FT_DIR; strcpy_local(g_dir_entry_buffer[0].name,".");
    g_dir_entry_buffer[1].inode=parent;  g_dir_entry_buffer[1].rec_len=sizeof(struct Ext2DirEntry);
    g_dir_entry_buffer[1].name_len=2;    g_dir_entry_buffer[1].file_type=EXT2_FT_DIR; strcpy_local(g_dir_entry_buffer[1].name,"..");
    if (!write_block(lba, g_dir_entry_buffer)) { free_block(lba); free_inode(ino); return false; }

    if (!dir_add(parent, ino, name, name_len, EXT2_FT_DIR)) {
        free_block(lba); free_inode(ino); return false;
    }

    // Reload parent inode karena dir_add mungkin sudah mengubahnya
    if (!load_inode(parent, &p)) return false;

    // update linkcount parent
    p.links_count++;
    if (!store_inode(parent, &p)) return false;

    if (out_child_ino) *out_child_ino = ino;
    return true;
}

static bool ext2_create_file_at(uint32_t parent, const char *name, uint8_t name_len, uint32_t *out_child_ino) {
    if (!name || name_len==0) return false;

    struct Ext2Inode p; if (!load_inode(parent, &p)) return false;
    if ((p.mode & EXT2_S_IFDIR) == 0) return false;

    if (dir_find_entry(parent, name, name_len, 0,0,0) >= 0) return false;

    uint32_t ino; if (!alloc_inode(&ino)) return false;

    struct Ext2Inode fi; memset_local(&fi, 0, sizeof fi);
    fi.mode        = EXT2_S_IFREG;
    fi.links_count = 1;
    fi.size        = 0;
    fi.blocks      = 0;

    if (!store_inode(ino, &fi)) { free_inode(ino); return false; }
    if (!dir_add(parent, ino, name, name_len, EXT2_FT_REG)) {
        free_inode(ino); return false;
    }

    if (out_child_ino) *out_child_ino = ino;
    return true;
}

// write by inode (supports indirect blocks)
static bool ext2_write_file_inode(uint32_t ino, const void *buf, uint32_t size, uint32_t off) {
    struct Ext2Inode fi;
    if (!load_inode(ino, &fi)) return false;
    if ((fi.mode & EXT2_S_IFREG) == 0) return false;

    const uint8_t *src = (const uint8_t*)buf;
    uint32_t end = off + size;
    uint32_t pos = off;

    while (pos < end) {
        uint32_t bi  = pos / FS_BLOCK_SIZE;
        uint32_t bo  = pos % FS_BLOCK_SIZE;
        
        /* Allocate block if needed (supports indirect) */
        uint32_t lba = allocate_file_block(&fi, bi);
        if (lba == 0) return false;  /* Failed to allocate */

        if (!read_block(lba, g_file_io_buffer)) return false;

        uint32_t can  = FS_BLOCK_SIZE - bo;
        uint32_t need = end - pos;
        uint32_t n    = (need < can) ? need : can;
        for (uint32_t i=0;i<n;i++) g_file_io_buffer[bo+i] = src[pos - off + i];

        if (!write_block(lba, g_file_io_buffer)) return false;
        pos += n;
    }

    if (pos > fi.size) fi.size = pos;   // gunakan 'pos' (jumlah byte yang benar-benar tertulis)
    return store_inode(ino, &fi);
}

// read by inode (supports indirect blocks)
static int ext2_read_file_inode(uint32_t ino, void *buf, uint32_t size, uint32_t off) {
    struct Ext2Inode fi;
    if (!load_inode(ino, &fi)) return -1;
    if ((fi.mode & EXT2_S_IFREG) == 0) return -1;

    if (off >= fi.size) return 0;
    uint32_t remain = fi.size - off;
    if (size > remain) size = remain;

    uint8_t *dst = (uint8_t*)buf;
    uint32_t end = off + size;
    uint32_t pos = off;

    while (pos < end) {
        uint32_t bi  = pos / FS_BLOCK_SIZE;
        uint32_t bo  = pos % FS_BLOCK_SIZE;
        
        /* Get block LBA (supports indirect) */
        uint32_t lba = get_file_block_lba(&fi, bi);
        if (lba == 0) break;  /* Block doesn't exist (sparse or error) */

        if (!read_block(lba, g_file_io_buffer)) break;

        uint32_t can  = FS_BLOCK_SIZE - bo;
        uint32_t need = end - pos;
        uint32_t n    = (need < can) ? need : can;
        for (uint32_t i=0;i<n;i++) dst[pos - off + i] = g_file_io_buffer[bo+i];

        pos += n;
    }
    return (int)(pos - off);
}

bool ext2_create_dir(const char *path) {
    if (!path || path[0]!='/') return false;
    if (is_root_path(path)) return true;

    uint32_t parent;
    char base[FS_MAX_FILENAME+1];
    if (!resolve_parent_and_basename(path, &parent, base)) return false;

    struct Ext2Inode p; if (!load_inode(parent, &p)) return false;
    if ((p.mode & EXT2_S_IFDIR) == 0) return false;

    if (dir_find_entry(parent, base, strlen_local(base), 0,0,0) >= 0) return false;

    uint32_t ino;
    if (!alloc_inode(&ino)) return false;

    struct Ext2Inode di; memset_local(&di, 0, sizeof di);
    di.mode        = EXT2_S_IFDIR;
    di.links_count = 2;
    di.size        = FS_BLOCK_SIZE;
    di.blocks      = 1;

    uint32_t lba;
    if (!alloc_block(&lba)) { free_inode(ino); return false; }
    di.direct[0] = lba;

    if (!store_inode(ino, &di)) { free_block(lba); free_inode(ino); return false; }

    memset_local(g_dir_entry_buffer, 0, sizeof(struct Ext2DirEntry) * ENTRIES_PER_BLOCK);
    g_dir_entry_buffer[0].inode=ino; g_dir_entry_buffer[0].rec_len=sizeof(struct Ext2DirEntry);
    g_dir_entry_buffer[0].name_len=1; g_dir_entry_buffer[0].file_type=EXT2_FT_DIR; strcpy_local(g_dir_entry_buffer[0].name,".");
    g_dir_entry_buffer[1].inode=parent; g_dir_entry_buffer[1].rec_len=sizeof(struct Ext2DirEntry);
    g_dir_entry_buffer[1].name_len=2; g_dir_entry_buffer[1].file_type=EXT2_FT_DIR; strcpy_local(g_dir_entry_buffer[1].name,"..");

    if (!write_block(lba, g_dir_entry_buffer)) { free_block(lba); free_inode(ino); return false; }

    uint8_t base_len = (uint8_t)strlen_local(base);
    if (!dir_add(parent, ino, base, base_len, EXT2_FT_DIR)) { free_block(lba); free_inode(ino); return false; }

    // Reload parent inode karena dir_add mungkin sudah mengubahnya
    if (!load_inode(parent, &p)) return false;

    p.links_count++;
    if (!store_inode(parent, &p)) return false;

    return true;
}

bool ext2_create_file(const char *path) {
    if (!path || path[0]!='/') return false;

    uint32_t parent;
    char base[FS_MAX_FILENAME+1];
    if (!resolve_parent_and_basename(path, &parent, base)) return false;

    struct Ext2Inode p; if (!load_inode(parent, &p)) return false;
    if ((p.mode & EXT2_S_IFDIR) == 0) return false;

    if (dir_find_entry(parent, base, strlen_local(base), 0,0,0) >= 0) return false;

    uint32_t ino; if (!alloc_inode(&ino)) return false;

    struct Ext2Inode fi; memset_local(&fi, 0, sizeof fi);
    fi.mode        = EXT2_S_IFREG;
    fi.links_count = 1;
    fi.size        = 0;
    fi.blocks      = 0;

    if (!store_inode(ino, &fi)) { free_inode(ino); return false; }
    uint8_t base_len = (uint8_t)strlen_local(base);
    if (!dir_add(parent, ino, base, base_len, EXT2_FT_REG)) { free_inode(ino); return false; }
    return true;
}

static bool ensure_block_for_file(struct Ext2Inode *fi, uint32_t block_index) {
    /* Use the new allocate_file_block which supports indirect blocks */
    uint32_t lba = allocate_file_block(fi, block_index);
    return (lba != 0);
}

bool ext2_write_file(const char *path, const void *buf, uint32_t size, uint32_t off) {
    if (!path || !buf) return false;
    int ino = resolve_path_to_inode(path);
    if (ino < 0) return false;

    struct Ext2Inode fi;
    if (!load_inode((uint32_t)ino, &fi)) return false;
    if ((fi.mode & EXT2_S_IFREG) == 0) return false;

    const uint8_t *src = (const uint8_t*)buf;
    uint32_t end = off + size;
    uint32_t pos = off;

    while (pos < end) {
        uint32_t bi  = pos / FS_BLOCK_SIZE;        /* block index in file */
        uint32_t bo  = pos % FS_BLOCK_SIZE;        /* offset inside block */

        if (!ensure_block_for_file(&fi, bi)) return false;

        /* Get the LBA (now supports indirect) */
        uint32_t lba = get_file_block_lba(&fi, bi);
        if (lba == 0) return false;

        uint8_t  blk[FS_BLOCK_SIZE];
        if (!read_block(lba, blk)) return false;

        uint32_t can = FS_BLOCK_SIZE - bo;
        uint32_t need = end - pos;
        uint32_t n = (need < can) ? need : can;

        for (uint32_t i=0;i<n;i++) blk[bo+i] = src[pos - off + i];

        if (!write_block(lba, blk)) return false;

        pos += n;
    }

    if (end > fi.size) fi.size = end;

    if (!store_inode((uint32_t)ino, &fi)) return false;
    return true;
}

int ext2_read_file(const char *path, void *buf, uint32_t size, uint32_t off) {
    if (!path || !buf) return -1;
    int ino = resolve_path_to_inode(path);
    if (ino < 0) return -1;

    struct Ext2Inode fi;
    if (!load_inode((uint32_t)ino, &fi)) return -1;
    if ((fi.mode & EXT2_S_IFREG) == 0) return -1;

    if (off >= fi.size) return 0;
    uint32_t remain = fi.size - off;
    if (size > remain) size = remain;

    uint8_t *dst = (uint8_t*)buf;
    uint32_t end = off + size;
    uint32_t pos = off;

    while (pos < end) {
        uint32_t bi  = pos / FS_BLOCK_SIZE;
        uint32_t bo  = pos % FS_BLOCK_SIZE;

        /* Get block LBA (supports indirect) */
        uint32_t lba = get_file_block_lba(&fi, bi);
        if (lba == 0) break; /* sparse tidak didukung */

        if (!read_block(lba, g_file_io_buffer)) break;

        uint32_t can = FS_BLOCK_SIZE - bo;
        uint32_t need = end - pos;
        uint32_t n = (need < can) ? need : can;

        for (uint32_t i=0;i<n;i++) dst[pos - off + i] = g_file_io_buffer[bo+i];

        pos += n;
    }

    return (int)(pos - off);
}

bool ext2_delete(const char *path) {
    if (!path || !path[0] || path[0]!='/') return false;
    if (is_root_path(path)) return false; /* jangan hapus root */

    uint32_t parent; char base[FS_MAX_FILENAME+1];
    if (!resolve_parent_and_basename(path, &parent, base)) return false;

    uint32_t lba_slot; uint32_t slot_idx; struct Ext2DirEntry ent;
    int ino = dir_find_entry(parent, base, strlen_local(base), &lba_slot, &slot_idx, &ent);
    if (ino < 0) return false;

    struct Ext2Inode node;
    if (!load_inode((uint32_t)ino, &node)) return false;

    if (node.mode & EXT2_S_IFDIR) {
        if (!dir_is_empty((uint32_t)ino)) return false;

        /* Free direct blocks */
        for (int i=0;i<FS_MAX_DIRECT_PTRS;i++) {
            if (node.direct[i]) { free_block(node.direct[i]); node.direct[i]=0; }
        }
        
        /* Note: directories don't use indirect blocks in this implementation */
        
        node.size = 0; node.blocks = 0;
        store_inode((uint32_t)ino, &node);

        struct Ext2Inode p;
        if (load_inode(parent, &p)) { if (p.links_count) p.links_count--; store_inode(parent, &p); }
    } else if (node.mode & EXT2_S_IFREG) {
        /* Free direct blocks */
        for (int i=0;i<FS_MAX_DIRECT_PTRS;i++) {
            if (node.direct[i]) { free_block(node.direct[i]); node.direct[i]=0; }
        }
        
        /* Free indirect blocks if present */
        if (node.single_indirect != 0) {
            if (read_block(node.single_indirect, g_indirect_block_buffer)) {
                /* Free all data blocks pointed to by indirect block */
                for (uint32_t i = 0; i < (FS_BLOCK_SIZE / sizeof(uint32_t)); i++) {
                    if (g_indirect_block_buffer[i] != 0) {
                        free_block(g_indirect_block_buffer[i]);
                    }
                }
            }
            /* Free the indirect block itself */
            free_block(node.single_indirect);
            node.single_indirect = 0;
        }
        
        node.size = 0; node.blocks = 0;
        store_inode((uint32_t)ino, &node);
    } else {
        return false;
    }

    if (!dir_remove(parent, base, strlen_local(base))) return false;
    if (!free_inode((uint32_t)ino)) return false;

    return true;
}

/* Debug utility: optional */
void ext2_list_dir(const char *path) {
    (void)path;
}

/* =========================================================
 *  2.6: DriverRequest adaptor (sesuai buku)
 * ========================================================= */
static bool name_ok(const char *n, uint8_t len) {
    if (!n) return false;
    if (len == 0 || len > FS_MAX_FILENAME) return false;
    for (uint8_t i=0;i<len;i++) if (n[i] == '/' || n[i] == 0) return false;
    return true;
}

static bool is_dot_or_dotdot(const char *n, uint8_t len) {
    return (len==1 && n[0]=='.') || (len==2 && n[0]=='.' && n[1]=='.');
}

static int parent_is_dir(uint32_t ino) {
    struct Ext2Inode p;
    if (!load_inode(ino, &p)) return 0;
    return (p.mode & EXT2_S_IFDIR) ? 1 : 0;
}
static int build_abs_path(char *out, uint32_t outsz, uint32_t parent_ino, const char *name, uint8_t name_len) {
    // Need: "/" + name + '\0'  => 1 + name_len + 1
    uint32_t need = 1u + (uint32_t)name_len + 1u;
    if (outsz < need) return 0;

    if (parent_ino != FS_ROOT_INO) return 0;  // minimal version: only root as parent

    out[0] = '/';
    for (uint8_t i = 0; i < name_len; i++) out[1 + i] = name[i];
    out[1 + name_len] = 0;
    return 1;
}


/* READ (file) */
int32_t read(struct EXT2DriverRequest *req) {
    if (!req) return -1;
    if (!name_ok(req->name, req->name_len)) return -1;
    if (!parent_is_dir(req->parent_inode)) return 4;

    int child = dir_find_entry(req->parent_inode, req->name, req->name_len, 0,0,0);
    if (child < 0) return 3;

    struct Ext2Inode fi;
    if (!load_inode((uint32_t)child, &fi)) return -1;
    if ((fi.mode & EXT2_S_IFREG) == 0) return 1;

    // Remove this check - read what fits in buffer
    // if (req->buffer_size < fi.size) return 2;
    
    // Read up to buffer_size or file_size, whichever is smaller
    uint32_t read_size = (req->buffer_size < fi.size) ? req->buffer_size : fi.size;
    
    int n = ext2_read_file_inode((uint32_t)child, req->buf, read_size, 0);
    if (n < 0) return -1;
    
    // Update buffer_size to actual bytes read
    req->buffer_size = read_size;
    
    return 0;
}


/* READ DIRECTORY */
int32_t read_directory(struct EXT2DriverRequest *req) {
    if (!req || !req->buf) return -1;
    if (req->name_len != 0 && !name_ok(req->name, req->name_len)) return -1;

    // Pastikan parent inode valid & direktori
    struct Ext2Inode parent;
    if (!load_inode(req->parent_inode, &parent)) return 4;
    if ((parent.mode & EXT2_S_IFDIR) == 0) return 4;

    // Tentukan inode direktori yang mau dibaca
    uint32_t dir_ino = req->parent_inode;
    if (req->name_len > 0) {
        // Cari anak bernama req->name di dalam parent
        int child = dir_find_entry(req->parent_inode, req->name, req->name_len, 0, 0, 0);
        if (child < 0) return 3; // tidak ditemukan
        dir_ino = (uint32_t)child;
    }

    // Muat inode direktori target
    struct Ext2Inode di;
    if (!load_inode(dir_ino, &di)) return -1;
    if ((di.mode & EXT2_S_IFDIR) == 0) return 1; // target bukan folder

    // === Pass-1: hitung total entry valid ===
    uint32_t total = 0;
    for (int i = 0; i < FS_MAX_DIRECT_PTRS; i++) {
        uint32_t lba = di.direct[i];
        if (!lba) continue;
        if (!read_block(lba, g_dir_entry_buffer)) return -1;
        for (uint32_t s = 0; s < ENTRIES_PER_BLOCK; s++) {
            if (g_dir_entry_buffer[s].inode != 0) total++;
        }
    }

    uint32_t max_entries = req->buffer_size / sizeof(struct Ext2DirEntry);
    if (total > max_entries) return 2; // buffer kurang

    // === Pass-2: salin ke buffer user ===
    uint32_t w = 0;
    for (int i = 0; i < FS_MAX_DIRECT_PTRS; i++) {
        uint32_t lba = di.direct[i];
        if (!lba) continue;
        if (!read_block(lba, g_dir_entry_buffer)) return -1;
        for (uint32_t s = 0; s < ENTRIES_PER_BLOCK; s++) {
            if (g_dir_entry_buffer[s].inode == 0) continue;
            ((struct Ext2DirEntry*)req->buf)[w++] = g_dir_entry_buffer[s];
        }
    }
    return 0;
}


/* WRITE (file/dir) */
int32_t write(struct EXT2DriverRequest *req) {
    if (!req) return -1;
    if (!name_ok(req->name, req->name_len)) return -1;
    if (is_dot_or_dotdot(req->name, req->name_len)) return 1;
    if (!parent_is_dir(req->parent_inode)) return 4;

    // sudah ada?
    int child = dir_find_entry(req->parent_inode, req->name, req->name_len, 0,0,0);
    if (req->is_directory) {
        if (child >= 0) {
            return 1; // EEXIST
        }
        uint32_t ino_new;
        if (!ext2_create_dir_at(req->parent_inode, req->name, req->name_len, &ino_new)) return -1;
        return 0;
    } else {
        if (child < 0) {
            uint32_t ino_new;
            if (!ext2_create_file_at(req->parent_inode, req->name, req->name_len, &ino_new)) return -1;
            child = (int)ino_new;
        } else {
            // pastikan bukan direktori
            struct Ext2Inode n;
            if (!load_inode((uint32_t)child, &n)) return -1;
            if ((n.mode & EXT2_S_IFREG) == 0) return 1;
        }
        if (req->buffer_size > 0 && req->buf) {
            if (!ext2_write_file_inode((uint32_t)child, req->buf, req->buffer_size, 0)) return -1;
        }
        return 0;
    }
}


/* DELETE */
int32_t delete(struct EXT2DriverRequest *req) {
    if (!req) return -1;
    if (!name_ok(req->name, req->name_len)) return -1;
    if (is_dot_or_dotdot(req->name, req->name_len)) return 1;
    if (!parent_is_dir(req->parent_inode)) return 4;

    uint32_t lba_slot, slot_idx; struct Ext2DirEntry ent;
    int ino = dir_find_entry(req->parent_inode, req->name, req->name_len, &lba_slot, &slot_idx, &ent);
    if (ino < 0) return 3;

    struct Ext2Inode node;
    if (!load_inode((uint32_t)ino, &node)) return -1;

    if (node.mode & EXT2_S_IFDIR) {
        if (!dir_is_empty((uint32_t)ino)) return 2; // tak kosong
    }

    // free semua blok data (direct blocks)
    for (int i=0;i<FS_MAX_DIRECT_PTRS;i++) {
        if (node.direct[i]) { free_block(node.direct[i]); node.direct[i]=0; }
    }
    
    // free indirect blocks if present (for files)
    if (node.single_indirect != 0) {
        if (read_block(node.single_indirect, g_indirect_block_buffer)) {
            /* Free all data blocks pointed to by indirect block */
            for (uint32_t i = 0; i < (FS_BLOCK_SIZE / sizeof(uint32_t)); i++) {
                if (g_indirect_block_buffer[i] != 0) {
                    free_block(g_indirect_block_buffer[i]);
                }
            }
        }
        /* Free the indirect block itself */
        free_block(node.single_indirect);
        node.single_indirect = 0;
    }
    
    node.size = 0; node.blocks = 0;
    store_inode((uint32_t)ino, &node);

    // hapus entry dari parent
    if (!dir_remove(req->parent_inode, req->name, req->name_len)) return -1;

    // inode free
    if (!free_inode((uint32_t)ino)) return -1;

    // kalau yang dihapus folder, kurangi linkcount parent
    if (node.mode & EXT2_S_IFDIR) {
        struct Ext2Inode p;
        if (load_inode(req->parent_inode, &p)) {
            if (p.links_count) p.links_count--;
            store_inode(req->parent_inode, &p);
        }
    }
    return 0;
}


/* static assert: superblock harus 512B */
typedef char _static_assert_sb_size[(sizeof(struct Ext2Superblock) == FS_BLOCK_SIZE) ? 1 : -1];
