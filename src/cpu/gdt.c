#include "header/cpu/gdt.h"
#include "header/interrupt.h" // untuk _interrupt_tss_entry & struct TSSEntry

/*
 * global_descriptor_table berisi:
 * 0: Null
 * 1: Kernel Code
 * 2: Kernel Data
 * 3: User   Code (DPL=3)
 * 4: User   Data (DPL=3)
 * 5: TSS Descriptor
 */

struct GlobalDescriptorTable global_descriptor_table = {
    .table = {
        /* 0: Null Descriptor */
        {
            .limit_low = 0x0000,
            .base_low = 0x0000,
            .base_mid = 0x00,
            .access = 0x00,
            .granularity = 0x00,
            .base_high = 0x00,
        },

        /* 1: Kernel Code Segment */
        {
            .limit_low = 0xFFFF,
            .base_low = 0x0000,
            .base_mid = 0x00,
            .access = GDT_ACCESS_KERNEL_CODE, /* 0x9A */
            .granularity = 0xCF,
            .base_high = 0x00,
        },

        /* 2: Kernel Data Segment */
        {
            .limit_low = 0xFFFF,
            .base_low = 0x0000,
            .base_mid = 0x00,
            .access = GDT_ACCESS_KERNEL_DATA, /* 0x92 */
            .granularity = 0xCF,
            .base_high = 0x00,
        },

        /* 3: User Code Segment (DPL = 3) */
        {
            .limit_low = 0xFFFF,
            .base_low = 0x0000,
            .base_mid = 0x00,
            .access = 0xFA,      /* 1 1 1 1 1 0 1 0  => P=1, DPL=3, S=1, Type=code */
            .granularity = 0xCF, /* 4GiB limit, 4KiB granularity, 32-bit segment */
            .base_high = 0x00,
        },

        /* 4: User Data Segment (DPL = 3) */
        {
            .limit_low = 0xFFFF,
            .base_low = 0x0000,
            .base_mid = 0x00,
            .access = 0xF2, /* 1 1 1 1 0 0 1 0  => P=1, DPL=3, S=1, Type=data */
            .granularity = 0xCF,
            .base_high = 0x00,
        },

        /* 5: TSS Descriptor (System Segment, DPL = 0) */
        {
            .limit_low = sizeof(struct TSSEntry) & 0xFFFF,
            .base_low = 0x0000,
            .base_mid = 0x00,
            .access = 0x89,                                                    /* P=1, DPL=0, S=0, Type=1001b (TSS 32-bit available) */
            .granularity = ((sizeof(struct TSSEntry) & 0xF0000) >> 16) | 0x40, /* 32-bit */
            .base_high = 0x00,
        },

        /* 6: (Optional padding / null) */
        {0}}};

/* GDTR menunjuk ke global_descriptor_table */
struct GDTR _gdt_gdtr = {
    .size = sizeof(global_descriptor_table) - 1,
    .address = &global_descriptor_table,
};

/* Optional: di sini no-op krn sudah static init */
void gdt_init(void)
{
    /* no-op */
}

/*
 * Pasang alamat TSS ke descriptor #5
 * (akan dipanggil sebelum ltr di tahap selanjutnya)
 */
void gdt_install_tss(void)
{
    uint32_t base = (uint32_t)&_interrupt_tss_entry;
    uint32_t limit = sizeof(struct TSSEntry) - 1;

    /* set base parts */
    global_descriptor_table.table[5].base_low  = base & 0xFFFF;
    global_descriptor_table.table[5].base_mid  = (base >> 16) & 0xFF;
    global_descriptor_table.table[5].base_high = (base >> 24) & 0xFF;

    /* set limit low */
    global_descriptor_table.table[5].limit_low = limit & 0xFFFF;

    /* access: 0x89 -> present, DPL=0, system, 32-bit TSS available */
    global_descriptor_table.table[5].access = 0x89;

    /* granularity: high 4 bits = (limit >> 16) & 0x0F, no G/B flags for TSS */
    global_descriptor_table.table[5].granularity = (uint8_t)((limit >> 16) & 0x0F);
}
