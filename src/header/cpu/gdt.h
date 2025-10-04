#ifndef _GDT_H
#define _GDT_H

#include <stdint.h>

/* ---- Konstanta umum ---- */
#define GDT_MAX_ENTRY_COUNT 32

/* Selector sesuai urutan entry:
 *  index 0: Null
 *  index 1: Kernel Code  -> selector = 1 << 3 = 0x08
 *  index 2: Kernel Data  -> selector = 2 << 3 = 0x10
 */
#define GDT_KERNEL_CODE_SEGMENT_SELECTOR 0x08
#define GDT_KERNEL_DATA_SEGMENT_SELECTOR 0x10

/* ---- Nilai access byte & flags yang umum dipakai ----
 * access (bit: P DPL S Type):
 *   Code exec/read : 0x9A (1001 1010)
 *   Data read/write: 0x92 (1001 0010)
 *
 * flags (nibble high pada granularity):
 *   G=1 (4KiB), D/B=1 (32-bit), L=0, AVL=0 -> 0xC0
 */
#define GDT_ACCESS_KERNEL_CODE 0x9A
#define GDT_ACCESS_KERNEL_DATA 0x92
#define GDT_FLAGS_GRAN_4K_32   0xC0

/* ----------------------------------------------------------------
 * Segment Descriptor 8 byte (harus persis urutannya seperti Intel)
 * [0..15]  limit low
 * [16..31] base  low
 * [32..39] base  mid
 * [40..47] access
 * [48..55] granularity (limit high 4 bit | flags 4 bit)
 * [56..63] base  high
 * ----------------------------------------------------------------
 * Catatan:
 * - Menghindari bit-field agar layout tidak berubah karena compiler.
 * - Nama "limit_low" di sini ekuivalen dengan "segment_low" yang ada di draft kamu.
 */
struct __attribute__((packed)) SegmentDescriptor {
    uint16_t limit_low;     /* 0..15  */
    uint16_t base_low;      /* 16..31 */
    uint8_t  base_mid;      /* 32..39 */
    uint8_t  access;        /* 40..47 */
    uint8_t  granularity;   /* 48..55 (limit_hi | flags) */
    uint8_t  base_high;     /* 56..63 */
};

/* Tabel GDT */
struct __attribute__((packed)) GlobalDescriptorTable {
    struct SegmentDescriptor table[GDT_MAX_ENTRY_COUNT];
};

/* GDTR (ukuran = sizeof(GDT) - 1, address = pointer ke GDT) */
struct __attribute__((packed)) GDTR {
    uint16_t size;
    struct GlobalDescriptorTable *address;
};

/* Disediakan/diinisialisasi di gdt.c */
extern struct GDTR _gdt_gdtr;
extern struct GlobalDescriptorTable global_descriptor_table;

/* Inisialisasi isi GDT (null, kernel code, kernel data) */
void gdt_init(void);

#endif /* _GDT_H */
