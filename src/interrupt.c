#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/interrupt.h"
#include "header/cpu/portio.h"


void io_wait(void) {
    out(0x80, 0);
}

void pic_ack(uint8_t irq) {
    if (irq >= 8) out(PIC2_COMMAND, PIC_ACK);
    out(PIC1_COMMAND, PIC_ACK);
}

void pic_remap(void) {
    // Starts the initialization sequence in cascade mode
    out(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4); 
    io_wait();
    out(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    out(PIC1_DATA, PIC1_OFFSET); // ICW2: Master PIC vector offset
    io_wait();
    out(PIC2_DATA, PIC2_OFFSET); // ICW2: Slave PIC vector offset
    io_wait();
    out(PIC1_DATA, 0b0100); // ICW3: tell Master PIC, slave PIC at IRQ2 (0000 0100)
    io_wait();
    out(PIC2_DATA, 0b0010); // ICW3: tell Slave PIC its cascade identity (0000 0010)
    io_wait();

    out(PIC1_DATA, ICW4_8086);
    io_wait();
    out(PIC2_DATA, ICW4_8086);
    io_wait();

    // Disable all interrupts
    out(PIC1_DATA, PIC_DISABLE_ALL_MASK);
    out(PIC2_DATA, PIC_DISABLE_ALL_MASK);
}

void main_interrupt_handler(struct InterruptFrame frame) {
    uint32_t vec = frame.int_number;

    switch (vec) {
        case PIC1_OFFSET + IRQ_TIMER: // usually 0x20
            pic_ack(IRQ_TIMER);
            // handle timer (tick, scheduler, etc.)
            break;

        case PIC1_OFFSET + IRQ_KEYBOARD: // usually 0x21
            pic_ack(IRQ_KEYBOARD);
            // read scancode: uint8_t sc = inb(0x60);
            break;

        default:
            /* acknowledge if vector came from PICs */
            if (vec >= PIC1_OFFSET && vec < PIC2_OFFSET + 8) {
                uint8_t irq_no = (vec >= PIC2_OFFSET) ? (vec - PIC2_OFFSET + 8) : (vec - PIC1_OFFSET);
                pic_ack(irq_no);
            }
            break;
    }
}
