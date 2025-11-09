#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/idt.h"
#include "header/cpu/gdt.h"

struct InterruptDescriptorTable interrupt_descriptor_table;

struct IDTR _idt_idtr;

extern void* isr_stub_table[ISR_STUB_TABLE_LIMIT];

void initialize_idt(void) {
    for (int i = 0; i < 64; i++) {
        set_interrupt_gate(
            i, 
            isr_stub_table[i],
            GDT_KERNEL_CODE_SEGMENT_SELECTOR,
            0 // Privilege level = 0 (kernel)
        );
    }

    set_interrupt_gate(
        0x30,                              // interrupt vector number
        isr_stub_table[0x30],                           // handler function
        GDT_KERNEL_CODE_SEGMENT_SELECTOR,  // same segment selector
        0x3                                  // DPL = 3 (accessible from user mode)
    );

    // Siapkan IDTR
    _idt_idtr.size = sizeof(interrupt_descriptor_table.table) - 1;
    _idt_idtr.address = &interrupt_descriptor_table;

    __asm__ volatile("lidt %0" : : "m"(_idt_idtr));
}

void set_interrupt_gate(
    uint8_t  int_vector, 
    void     *handler_address, 
    uint16_t gdt_seg_selector, 
    uint8_t  privilege
) {
    struct IDTGate *idt_int_gate = &interrupt_descriptor_table.table[int_vector];
    
    // Use &-bitmask, bitshift, and casting for offset 
    uint32_t handler = (uint32_t) handler_address;

    idt_int_gate->offset_low  = handler & 0xFFFF;
    idt_int_gate->offset_high = (handler >> 16) & 0xFFFF;
    idt_int_gate->selector    = gdt_seg_selector;
    idt_int_gate->zero        = 0;

    idt_int_gate->type_attr =
        (1 << 7) |              // Present
        ((privilege & 0x3) << 5) | // DPL
        (0 << 4) |              // Storage segment = 0
        (0xE);                  // 32-bit interrupt gate
}
