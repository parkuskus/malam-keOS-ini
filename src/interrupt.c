#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/interrupt.h"
#include "header/cpu/portio.h"
#include "header/keyboard.h"
#include "header/cpu/gdt.h"
#include "header/filesystem/ext2.h"
#include "header/text/framebuffer.h"

/* ==== PIC utils ==== */
void io_wait(void)
{
    out(0x80, 0);
}

void pic_ack(uint8_t irq)
{
    if (irq >= 8)
        out(PIC2_COMMAND, PIC_ACK);
    out(PIC1_COMMAND, PIC_ACK);
}

void pic_remap(void)
{
    // Starts the initialization sequence in cascade mode
    out(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    out(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();

    // ICW2: vector offsets
    out(PIC1_DATA, PIC1_OFFSET);
    io_wait();
    out(PIC2_DATA, PIC2_OFFSET);
    io_wait();

    // ICW3: wiring (slave on IRQ2)
    out(PIC1_DATA, 0b0100); // Master: bit2=1 -> slave on IRQ2
    io_wait();
    out(PIC2_DATA, 0b0010); // Slave: identity = 2
    io_wait();

    // ICW4: 8086 mode
    out(PIC1_DATA, ICW4_8086);
    io_wait();
    out(PIC2_DATA, ICW4_8086);
    io_wait();

    // Mask all IRQs (enable selectively later)
    out(PIC1_DATA, PIC_DISABLE_ALL_MASK);
    out(PIC2_DATA, PIC_DISABLE_ALL_MASK);
}

void debug_print(const char* s, uint8_t attr) {
    uint8_t row = 20, col = 0;
    while (*s) framebuffer_write(row, col++, *s++, attr, 0);
}

/* ==== Main interrupt dispatcher (called from ASM stubs) ==== */
void main_interrupt_handler(struct InterruptFrame frame)
{
    uint32_t vec = frame.int_number;

    switch (vec)
    {
    case PIC1_OFFSET + IRQ_TIMER: // usually 0x20
        pic_ack(IRQ_TIMER);
        // TODO: timer handling (ticks/scheduler) kalau diperlukan
        break;

    case PIC1_OFFSET + IRQ_KEYBOARD: // usually 0x21
        /* Jangan ACK di sini — keyboard_isr() akan baca scancode & ACK PIC */
        keyboard_isr();
        break;

    case 0x30: // System Call interrupt
        
        // debug_print("[syscall handler hit]\n", 0x0E);
        // puts("HIIII", 5, 0xF);
        syscall(frame);
        break;

    default:
        /* Acknowledge kalau vektor berasal dari PIC (master/slave) */
        if (vec >= PIC1_OFFSET && vec < PIC2_OFFSET + 8)
        {
            uint8_t irq_no = (vec >= PIC2_OFFSET) ? (uint8_t)(vec - PIC2_OFFSET + 8)
                                                  : (uint8_t)(vec - PIC1_OFFSET);
            pic_ack(irq_no);
        }
        break;
    }
}

struct TSSEntry _interrupt_tss_entry = {
    .ss0 = GDT_KERNEL_DATA_SEGMENT_SELECTOR,
};

#define KERNEL_STACK_SIZE 0x4000
__attribute__((aligned(16)))
static uint8_t kernel_stack[KERNEL_STACK_SIZE];

void set_tss_kernel_current_stack(void)
{
    _interrupt_tss_entry.ss0  = GDT_KERNEL_DATA_SEGMENT_SELECTOR; /* likely 0x10 */
    _interrupt_tss_entry.esp0 = (uint32_t)&kernel_stack[KERNEL_STACK_SIZE];
}

void print_uint32_hex(uint32_t val, uint8_t color) {
    for (int i = 7; i >= 0; --i) {
        uint8_t digit = (val >> (i * 4)) & 0xF;
        char hexchar = (digit < 10) ? ('0' + digit) : ('A' + (digit - 10));
        framebuffer_write(fb_cursor_row, fb_cursor_col, hexchar, color, 0x0);
        fb_cursor_col++;
        if (fb_cursor_col >= 80) {
            fb_cursor_col = 0;
            fb_cursor_row++;
            if (fb_cursor_row >= 25) fb_cursor_row = 0;
        }
    }
}


void syscall(struct InterruptFrame frame) {
   
    switch (frame.cpu.general.eax) {
        case 0:
            *((int8_t*) frame.cpu.general.ecx) = read(
                (struct EXT2DriverRequest*) frame.cpu.general.ebx
            );
            break;
        case 1: { /* FS read_directory (example) */
            /* implement similarly if you want */
            break;
        }
        case 2: { /* FS write */
            /* TODO: implement if needed */
            break;
        }
        case 3: { /* FS delete */
            /* TODO: implement */
            break;
        }
        case 4:
            get_keyboard_buffer((char*) frame.cpu.general.ebx);
            break;
        case 5: { /* Text output putchar(): ebx = char value (low 8 bits), ecx = color */
            putchar(
                *(char*)(frame.cpu.general.ebx),
                frame.cpu.general.ecx
            );
            break;
        }
        case 6:
            puts(
                (char*) frame.cpu.general.ebx, 
                frame.cpu.general.ecx, 
                frame.cpu.general.edx
            ); // Assuming puts() exist in kernel
            break;
        case 7: 
            keyboard_state_activate();
            break;
    }
}
