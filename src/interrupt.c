#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/interrupt.h"
#include "header/cpu/portio.h"
#include "header/keyboard.h"
#include "header/cpu/gdt.h"
#include "header/filesystem/ext2.h"
#include "header/text/framebuffer.h"
#include "header/driver/disk.h"

#ifndef USER_SPACE_LIMIT
#define USER_SPACE_LIMIT 0x00400000U /* user region: 0x00000000 .. 0x003FFFFF (4 MiB) */
#endif

/* Validate that [ptr, ptr+len) lies entirely in user-space address range */
static inline bool validate_user_ptr(const void *ptr, size_t len) {
    uintptr_t p = (uintptr_t)ptr;
    if (len == 0) return true;
    if (p >= USER_SPACE_LIMIT) return false;
    if ((p + (uintptr_t)len - 1) >= USER_SPACE_LIMIT) return false;
    return true;
}

/* Copy from user-space pointer to kernel buffer. Returns true on success. */
static inline bool copy_from_user(void *dst, const void *src_user, size_t len) {
    if (!validate_user_ptr(src_user, len)) return false;
    memcpy(dst, src_user, len);
    return true;
}

/* Copy kernel buffer to user-space pointer. Returns true on success. */
static inline bool copy_to_user(void *dst_user, const void *src, size_t len) {
    if (!validate_user_ptr(dst_user, len)) return false;
    memcpy(dst_user, src, len);
    return true;
}

static uint32_t strlen_kernel(const char *s) {
    uint32_t n = 0;
    while (s && s[n]) n++;
    return n;
}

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
        case 0: { /* read with path resolution */
            struct EXT2DriverRequest kernel_req;
            int8_t ret = -1;

            struct EXT2DriverRequest *user_req = 
                (struct EXT2DriverRequest *)frame.cpu.general.ebx;
            
            if (!copy_from_user(&kernel_req, user_req, sizeof(kernel_req))) {
                copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, 
                             &ret, sizeof(ret));
                break;
            }

            // Build path string from name array
            char path[256];
            if (kernel_req.name_len > 0 && kernel_req.name_len < 255) {
                for (int i = 0; i < kernel_req.name_len; i++)
                    path[i] = kernel_req.name[i];
                path[kernel_req.name_len] = '\0';
                
                // If it's a full path, resolve it
                if (path[0] == '/') {
                    uint32_t parent_ino;
                    char basename[FS_MAX_FILENAME + 1];
                    
                    if (!resolve_parent_and_basename(path, &parent_ino, basename)) {
                        ret = 3;  // Not found
                        copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, 
                                     &ret, sizeof(ret));
                        break;
                    }
                    
                    // Update request with resolved parent + basename
                    kernel_req.parent_inode = parent_ino;
                    kernel_req.name_len = strlen_kernel(basename);
                    for (int i = 0; i < kernel_req.name_len; i++)
                        kernel_req.name[i] = basename[i];
                }
            }

            // Allocate kernel buffer
            uint8_t kernel_buffer[4096];
            void *original_buf = kernel_req.buf;
            uint32_t original_size = kernel_req.buffer_size;
            
            kernel_req.buf = kernel_buffer;
            kernel_req.buffer_size = (original_size < sizeof(kernel_buffer)) 
                                     ? original_size : sizeof(kernel_buffer);
            
            ret = (int8_t)read(&kernel_req);
            
            if (ret == 0 && kernel_req.buffer_size > 0) {
                copy_to_user(original_buf, kernel_buffer, kernel_req.buffer_size);
            }
            
            copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, 
                         &ret, sizeof(ret));
            break;
        }

        case 1: { /* read_directory with path resolution */
            struct EXT2DriverRequest kernel_req;
            int8_t ret = -1;

            struct EXT2DriverRequest *user_req = 
                (struct EXT2DriverRequest *)frame.cpu.general.ebx;
            
            if (!copy_from_user(&kernel_req, user_req, sizeof(kernel_req))) {
                copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, 
                            &ret, sizeof(ret));
                break;
            }

            // Resolve path to inode if needed
            if (kernel_req.name_len > 0) {
                char path[256];
                if (kernel_req.name_len < 255) {
                    for (int i = 0; i < kernel_req.name_len; i++)
                        path[i] = kernel_req.name[i];
                    path[kernel_req.name_len] = '\0';
                    
                    if (path[0] == '/') {
                        // Resolve full path to inode
                        int ino = resolve_path_to_inode(path);
                        if (ino < 0) {
                            ret = 3;
                            copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, 
                                         &ret, sizeof(ret));
                            break;
                        }
                        
                        // List this directory
                        kernel_req.parent_inode = (uint32_t)ino;
                        kernel_req.name_len = 0;  // No child name
                    }
                }
            }

            // Allocate kernel buffer
            struct Ext2DirEntry kernel_buffer[64];
            void *original_buf = kernel_req.buf;
            uint32_t original_size = kernel_req.buffer_size;
            
            kernel_req.buf = (uint8_t*)kernel_buffer;
            kernel_req.buffer_size = sizeof(kernel_buffer);
            
            ret = (int8_t)read_directory(&kernel_req);
            
            if (ret == 0) {
                uint32_t copy_size = (original_size < sizeof(kernel_buffer)) 
                                    ? original_size : sizeof(kernel_buffer);
                copy_to_user(original_buf, kernel_buffer, copy_size);
            }
            
            copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, 
                        &ret, sizeof(ret));
            break;
        }

        case 2: { /* write with path resolution */
            struct EXT2DriverRequest kernel_request;
            int8_t ret = -1;

            struct EXT2DriverRequest *user_request = 
                (struct EXT2DriverRequest *)(uintptr_t)frame.cpu.general.ebx;

            if (!copy_from_user(&kernel_request, user_request, sizeof(kernel_request))) {
                copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
                break;
            }

            // Resolve path if needed
            if (kernel_request.name_len > 0) {
                char path[256];
                if (kernel_request.name_len < 255) {
                    for (int i = 0; i < kernel_request.name_len; i++)
                        path[i] = kernel_request.name[i];
                    path[kernel_request.name_len] = '\0';
                    
                    if (path[0] == '/') {
                        uint32_t parent_ino;
                        char basename[FS_MAX_FILENAME + 1];
                        
                        if (!resolve_parent_and_basename(path, &parent_ino, basename)) {
                            ret = 3;
                            copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
                            break;
                        }
                        
                        kernel_request.parent_inode = parent_ino;
                        kernel_request.name_len = strlen_kernel(basename);
                        for (int i = 0; i < kernel_request.name_len; i++)
                            kernel_request.name[i] = basename[i];
                    }
                }
            }

            enum { MAX_USER_WRITE_BUF = BLOCK_SIZE * 16 };
            if (kernel_request.buffer_size > 0) {
                if ((size_t)kernel_request.buffer_size > MAX_USER_WRITE_BUF) {
                    ret = -2;
                    copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
                    break;
                }
                if (!validate_user_ptr(kernel_request.buf, kernel_request.buffer_size)) {
                    ret = -3;
                    copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
                    break;
                }

                uint8_t kernel_buffer[MAX_USER_WRITE_BUF];
                if (!copy_from_user(kernel_buffer, kernel_request.buf, kernel_request.buffer_size)) {
                    ret = -4;
                    copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
                    break;
                }

                kernel_request.buf = kernel_buffer;
            }

            ret = (int8_t) write(&kernel_request);

            copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
            break;
        }

        case 3: { /* delete with path resolution */
            struct EXT2DriverRequest kernel_req;
            int8_t ret = -1;

            struct EXT2DriverRequest *user_req = 
                (struct EXT2DriverRequest *)(uintptr_t)frame.cpu.general.ebx;

            if (!copy_from_user(&kernel_req, user_req, sizeof(kernel_req))) {
                copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
                break;
            }

            // Resolve path
            if (kernel_req.name_len > 0) {
                char path[256];
                if (kernel_req.name_len < 255) {
                    for (int i = 0; i < kernel_req.name_len; i++)
                        path[i] = kernel_req.name[i];
                    path[kernel_req.name_len] = '\0';
                    
                    if (path[0] == '/') {
                        uint32_t parent_ino;
                        char basename[FS_MAX_FILENAME + 1];
                        
                        if (!resolve_parent_and_basename(path, &parent_ino, basename)) {
                            ret = 3;
                            copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
                            break;
                        }
                        
                        kernel_req.parent_inode = parent_ino;
                        kernel_req.name_len = strlen_kernel(basename);
                        for (int i = 0; i < kernel_req.name_len; i++)
                            kernel_req.name[i] = basename[i];
                    }
                }
            }

            ret = (int8_t) delete(&kernel_req);

            copy_to_user((void*)(uintptr_t)frame.cpu.general.ecx, &ret, sizeof(ret));
            break;
        }
        case 4:
            get_keyboard_buffer((char*) frame.cpu.general.ebx);
            break;
        case 5: { /* Text output putchar(): ebx = char value (low 8 bits), ecx = color */
            putchar(
                (char)(frame.cpu.general.ebx),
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
