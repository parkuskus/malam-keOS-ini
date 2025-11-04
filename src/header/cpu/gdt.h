#ifndef _GDT_H
#define _GDT_H

#include <stdint.h>

/* ---- Konstanta umum ---- */
#define GDT_MAX_ENTRY_COUNT 32

#define GDT_KERNEL_CODE_SEGMENT_SELECTOR 0x08
#define GDT_KERNEL_DATA_SEGMENT_SELECTOR 0x10

#define GDT_ACCESS_KERNEL_CODE 0x9A
#define GDT_ACCESS_KERNEL_DATA 0x92
#define GDT_FLAGS_GRAN_4K_32 0xC0

#define GDT_USER_CODE_SEGMENT_SELECTOR 0x18
#define GDT_USER_DATA_SEGMENT_SELECTOR 0x20
#define GDT_TSS_SELECTOR 0x28

struct __attribute__((packed)) SegmentDescriptor
{
    uint16_t limit_low;  /* 0..15  */
    uint16_t base_low;   /* 16..31 */
    uint8_t base_mid;    /* 32..39 */
    uint8_t access;      /* 40..47 */
    uint8_t granularity; /* 48..55 (limit_hi | flags) */
    uint8_t base_high;   /* 56..63 */
};

struct __attribute__((packed)) GlobalDescriptorTable
{
    struct SegmentDescriptor table[GDT_MAX_ENTRY_COUNT];
};

struct __attribute__((packed)) GDTR
{
    uint16_t size;
    struct GlobalDescriptorTable *address;
};

extern struct GDTR _gdt_gdtr;
extern struct GlobalDescriptorTable global_descriptor_table;

// Set GDT_TSS_SELECTOR with proper TSS values, accessing _interrupt_tss_entry
void gdt_install_tss(void);

void gdt_init(void);

#endif
