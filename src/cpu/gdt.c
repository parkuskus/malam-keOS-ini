#include "header/cpu/gdt.h"

/*
 * global_descriptor_table berisi 3 entri:
 * 0: Null
 * 1: Kernel Code  (base=0, limit=4GiB-1 via G=1; access=0x9A; flags=0xC0)
 * 2: Kernel Data  (base=0, limit=4GiB-1 via G=1; access=0x92; flags=0xC0)
 *
 * Granularity byte = limit_hi(4 bit) | flags(4 bit)
 * Dengan limit = 0x000FFFFF  -> limit_low = 0xFFFF, limit_hi = 0xF
 * flags = 0xC0 (G=1, D/B=1, L=0, AVL=0)  -> granularity = 0xCF
 */
struct GlobalDescriptorTable global_descriptor_table = {
    .table = {
        /* 0: Null Descriptor */
        {
            .limit_low   = 0x0000,
            .base_low    = 0x0000,
            .base_mid    = 0x00,
            .access      = 0x00,
            .granularity = 0x00,
            .base_high   = 0x00,
        },
        /* 1: Kernel Code Segment */
        {
            .limit_low   = 0xFFFF,
            .base_low    = 0x0000,
            .base_mid    = 0x00,
            .access      = GDT_ACCESS_KERNEL_CODE, /* 0x9A */
            .granularity = 0xCF,                   /* limit_hi=0xF | flags=0xC0 */
            .base_high   = 0x00,
        },
        /* 2: Kernel Data Segment */
        {
            .limit_low   = 0xFFFF,
            .base_low    = 0x0000,
            .base_mid    = 0x00,
            .access      = GDT_ACCESS_KERNEL_DATA, /* 0x92 */
            .granularity = 0xCF,                   /* limit_hi=0xF | flags=0xC0 */
            .base_high   = 0x00,
        },
    }
};

/* GDTR menunjuk ke global_descriptor_table; size = sizeof(GDT) - 1 */
struct GDTR _gdt_gdtr = {
    .size    = sizeof(global_descriptor_table) - 1,
    .address = &global_descriptor_table,
};

/* Opsional: dipanggil sebelum load_gdt(); di sini no-op krn sudah static init */
void gdt_init(void) {
    /* no-op: tabel & GDTR sudah diinisialisasi secara statik */
}
