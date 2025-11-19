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
#include "header/process/process.h"
#include "header/process/scheduler.h"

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

// static uint32_t strlen_kernel(const char *s) {
//     uint32_t n = 0;
//     while (s && s[n]) n++;
//     return n;
// }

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

/**
 * Get user ESP and SS from stack for interprivilege interrupts
 * For user->kernel interrupts, CPU pushes: SS, ESP, EFLAGS, CS, EIP
 * These are located after the InterruptFrame struct in memory
 * 
 * @param info Pointer to InterruptFrame
 * @param out_esp Output for user ESP
 * @param out_ss Output for user SS
 */
static void get_user_stack_info(struct InterruptFrame *info, uint32_t *out_esp, uint16_t *out_ss) {
    // Check if this is interprivilege interrupt (user->kernel)
    // CS has RPL bits 0-1, if non-zero then from user mode
    if ((info->int_stack.cs & 0x3) != 0) {
        // Interprivilege interrupt: ESP and SS are after the frame
        // Stack layout (from assembly):
        // [frame_ptr + sizeof(InterruptFrame) + 0] = user ESP
        // [frame_ptr + sizeof(InterruptFrame) + 4] = user SS
        uint32_t *stack_ptr = (uint32_t *)((uint8_t *)info + sizeof(struct InterruptFrame));
        *out_esp = stack_ptr[0];  // User ESP
        *out_ss = (uint16_t)stack_ptr[1];  // User SS
    } else {
        // Intraprivilege: kernel->kernel, use kernel segments
        *out_esp = info->cpu.stack.esp;  // Kernel ESP from pushad
        *out_ss = 0x10;  // Kernel data segment
    }
}

/**
 * Convert InterruptFrame to Process Context
 * Maps CPU register state from interrupt to context struct
 * 
 * @param info Pointer to InterruptFrame (needed to access stack beyond struct)
 * @return Context struct with all CPU state
 */
static struct Context interrupt_frame_to_context_ptr(struct InterruptFrame *info) {
    struct Context ctx;
    
    // Map general purpose registers (different order in InterruptFrame vs Context)
    // Context: EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI
    // CPURegister: EDI, ESI, EBP, ESP, EBX, EDX, ECX, EAX (from pushad)
    ctx.cpu_register[0] = info->cpu.general.eax;
    ctx.cpu_register[1] = info->cpu.general.ecx;
    ctx.cpu_register[2] = info->cpu.general.edx;
    ctx.cpu_register[3] = info->cpu.general.ebx;
    ctx.cpu_register[5] = info->cpu.stack.ebp;
    ctx.cpu_register[6] = info->cpu.index.esi;
    ctx.cpu_register[7] = info->cpu.index.edi;
    
    // Get user ESP and SS (correct for interprivilege interrupts)
    uint32_t user_esp;
    uint16_t user_ss;
    get_user_stack_info(info, &user_esp, &user_ss);
    ctx.cpu_register[4] = user_esp;  // ESP
    ctx.ss = user_ss;                 // SS
    
    // EIP, CS, EFLAGS from interrupt stack
    ctx.eip = info->int_stack.eip;
    
    // CRITICAL: Hardware clears IF during interrupt, we MUST restore it
    // DON'T use original EFLAGS - force set IF bit (0x200) + base flags
    // Base flags: bit 1 (reserved, always 1) = 0x02
    // IF flag: bit 9 = 0x200
    ctx.eflags = 0x202;  // Minimal EFLAGS with IF enabled
    
    // Preserve other flags from original EFLAGS if needed (carry, zero, etc.)
    uint32_t original_eflags = info->int_stack.eflags;
    ctx.eflags |= (original_eflags & 0xFD5);  // Preserve CF, PF, AF, ZF, SF, OF
    
    ctx.cs = (uint16_t) info->int_stack.cs;
    
    // Data segment registers
    ctx.ds = (uint16_t) info->cpu.segment.ds;
    ctx.es = (uint16_t) info->cpu.segment.es;
    ctx.fs = (uint16_t) info->cpu.segment.fs;
    ctx.gs = (uint16_t) info->cpu.segment.gs;
    
    // Page directory will be set by scheduler
    ctx.page_directory_virtual_addr = NULL;
    
    return ctx;
}

/* ==== Main interrupt dispatcher (called from ASM stubs) ==== */
void main_interrupt_handler(struct InterruptFrame *frame)
{
    uint32_t vec = frame->int_number;

    switch (vec)
    {
    case PIC1_OFFSET + IRQ_TIMER: // usually 0x20
        pic_ack(IRQ_TIMER);
        // Timer interrupt - save context and trigger scheduler (if enabled)
        {
            extern bool scheduler_is_enabled(void);
            extern void scheduler_save_context_to_current_running_pcb(struct Context ctx);
            extern void scheduler_switch_to_next_process(void) __attribute__((noreturn));
            extern struct ProcessControlBlock* process_get_current_running_pcb_pointer(void);
            
            // Check if interrupt came from USER mode (not kernel)
            // CS with RPL=3 means user mode (interrupt from user process)
            // Skip kernel interrupts to avoid saving kernel context
            uint16_t cs = (uint16_t)frame->int_stack.cs;
            bool from_user = (cs & 0x3) == 0x3;
            
            if (!from_user) {
                // Interrupt from KERNEL mode - ignore
                break;
            }
            
            // Only do context switch if scheduler is enabled
            if (scheduler_is_enabled()) {
                // Get current running process
                struct ProcessControlBlock *current_pcb = process_get_current_running_pcb_pointer();
                if (current_pcb == NULL) {
                    break;  // No running process, skip context switch
                }
                
                // Convert interrupt frame to context
                // Frame is now pointer to original stack - ESP/SS extraction works!
                struct Context current_context = interrupt_frame_to_context_ptr(frame);
                
                // Set page directory pointer from current PCB
                current_context.page_directory_virtual_addr = current_pcb->context.page_directory_virtual_addr;
                
                // Save context to current running process
                scheduler_save_context_to_current_running_pcb(current_context);
                
                // Switch to next process (does not return)
                scheduler_switch_to_next_process();
            }
        }
        break;

    case PIC1_OFFSET + IRQ_KEYBOARD: // usually 0x21
        /* Jangan ACK di sini — keyboard_isr() akan baca scancode & ACK PIC */
        keyboard_isr();
        break;

    case 0x30: // System Call interrupt
        
        // debug_print("[syscall handler hit]\n", 0x0E);
        // puts("HIIII", 5, 0xF);
        syscall(*frame);  // Pass by value for syscall (needs to modify frame)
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
        case 0: { /* read */
            struct EXT2DriverRequest *user_req = 
                (struct EXT2DriverRequest *)frame.cpu.general.ebx;
            int8_t *ret_ptr = (int8_t *)frame.cpu.general.ecx;
            
            struct EXT2DriverRequest kernel_req;
            char kernel_name_buf[256];  // No static!
            
            // Copy fields
            kernel_req.parent_inode = user_req->parent_inode;
            kernel_req.is_directory = user_req->is_directory;
            kernel_req.buffer_size = user_req->buffer_size;
            kernel_req.buf = user_req->buf;
            kernel_req.name_len = user_req->name_len;
            
            // Copy name string
            char *user_name = user_req->name;
            for (uint32_t i = 0; i < kernel_req.name_len && i < 255; i++) {
                kernel_name_buf[i] = user_name[i];
            }
            kernel_req.name = kernel_name_buf;
            
            // Parse path if starts with /
            if (kernel_req.name_len > 0 && kernel_name_buf[0] == '/') {
                kernel_req.parent_inode = 2;
                int new_len = 0;
                for (int i = 1; i < kernel_req.name_len; i++) {
                    kernel_name_buf[new_len++] = kernel_name_buf[i];
                }
                kernel_req.name_len = new_len;
            }
            
            // Allocate kernel buffer for read data
            uint8_t kernel_read_buf[4096];  // No static!
            
            // Zero it!
            for (uint32_t i = 0; i < 4096; i++) {
                kernel_read_buf[i] = 0;
            }
            
            void *user_buf = kernel_req.buf;
            kernel_req.buf = kernel_read_buf;
            
            int8_t ret = (int8_t)read(&kernel_req);
            
            // Copy data back to user
            if (ret == 0 && kernel_req.buffer_size > 0) {
                uint8_t *dst = (uint8_t *)user_buf;
                for (uint32_t i = 0; i < kernel_req.buffer_size && i < 4096; i++) {
                    dst[i] = kernel_read_buf[i];
                }
            }
            
            *ret_ptr = ret;
            break;
        }


        case 1: { /* readdir */
            struct EXT2DriverRequest *user_req = 
                (struct EXT2DriverRequest *)frame.cpu.general.ebx;
            int8_t *ret_ptr = (int8_t *)frame.cpu.general.ecx;
            
            struct EXT2DriverRequest kernel_req;
            char kernel_name_buf[256];
            
            // Copy fields
            kernel_req.parent_inode = user_req->parent_inode;
            kernel_req.is_directory = user_req->is_directory;
            kernel_req.buffer_size = user_req->buffer_size;
            kernel_req.buf = user_req->buf;
            kernel_req.name_len = user_req->name_len;
            
            // Copy name string
            char *user_name = user_req->name;
            for (uint32_t i = 0; i < kernel_req.name_len && i < 255; i++) {
                kernel_name_buf[i] = user_name[i];
            }
            kernel_name_buf[kernel_req.name_len] = '\0';
            kernel_req.name = kernel_name_buf;
            
            // For readdir: resolve path to get the directory's inode
            if (kernel_req.name_len > 0 && kernel_name_buf[0] == '/') {
                if (kernel_req.name_len == 1) {
                    // Special case: "/" means list root
                    kernel_req.parent_inode = 2;
                    kernel_req.name_len = 0;
                    kernel_req.name = NULL;
                } else {
                    // Path like "/parent/child" - resolve it to find the inode
                    int dir_inode = resolve_path_to_inode(kernel_name_buf);
                    
                    if (dir_inode >= 0) {
                        // Successfully found the directory - list it directly by inode
                        kernel_req.parent_inode = (uint32_t)dir_inode;
                        kernel_req.name_len = 0;
                        kernel_req.name = NULL;
                    } else {
                        // Path not found - try old simple method as fallback
                        kernel_req.parent_inode = 2;  // Start from root
                        int new_len = 0;
                        for (int i = 1; i < kernel_req.name_len; i++) {
                            kernel_name_buf[new_len++] = kernel_name_buf[i];
                        }
                        kernel_req.name_len = new_len;
                    }
                }
            }
            
            // Allocate kernel buffer for dir entries
            struct Ext2DirEntry kernel_dir_buf[64];

            for (int i = 0; i < 64; i++) {
                kernel_dir_buf[i].inode = 0;
            }

            void *user_buf = kernel_req.buf;
            kernel_req.buf = (uint8_t*)kernel_dir_buf;
            
            int8_t ret = (int8_t)read_directory(&kernel_req);
            
            // Copy entries back to user
            if (ret == 0) {
                uint8_t *src = (uint8_t *)kernel_dir_buf;
                uint8_t *dst = (uint8_t *)user_buf;
                uint32_t copy_size = (kernel_req.buffer_size < sizeof(kernel_dir_buf)) 
                                    ? kernel_req.buffer_size : sizeof(kernel_dir_buf);
                for (uint32_t i = 0; i < copy_size; i++) {
                    dst[i] = src[i];
                }
            }
            
            *ret_ptr = ret;
            break;
        }

        case 2: { /* syscall_writefile */
            struct EXT2DriverRequest *user_req = 
                (struct EXT2DriverRequest *)frame.cpu.general.ebx;
            int8_t *ret_ptr = (int8_t *)frame.cpu.general.ecx;
            
            struct EXT2DriverRequest kernel_req;
            
            // Copy fields
            kernel_req.parent_inode = user_req->parent_inode;
            kernel_req.is_directory = user_req->is_directory;
            kernel_req.buffer_size = user_req->buffer_size;
            kernel_req.buf = user_req->buf;
            kernel_req.name_len = user_req->name_len;
            
            // CRITICAL FIX: Copy the NAME STRING from user space to kernel space
            char kernel_name_buffer[256];  // Kernel-space buffer
            char *user_name_ptr = user_req->name;  // User-space pointer
            
            for (uint32_t i = 0; i < kernel_req.name_len && i < 255; i++) {
                kernel_name_buffer[i] = user_name_ptr[i];  // Copy byte by byte
            }
            kernel_name_buffer[kernel_req.name_len] = '\0';
            
            // Point kernel_req.name to our kernel buffer
            kernel_req.name = kernel_name_buffer;
            
            // If parent_inode is 0 or name starts with /, resolve the path
            if (kernel_req.parent_inode == 0 || 
                (kernel_req.name_len > 0 && kernel_req.name[0] == '/')) {
                
                // Use path resolution to find parent inode and basename
                char basename[FS_MAX_FILENAME + 1];
                uint32_t parent_inode;
                
                if (resolve_parent_and_basename(kernel_name_buffer, &parent_inode, basename)) {
                    // Successfully resolved path
                    kernel_req.parent_inode = parent_inode;
                    
                    // Copy basename back to name buffer
                    int i;
                    for (i = 0; basename[i] && i < FS_MAX_FILENAME; i++) {
                        kernel_name_buffer[i] = basename[i];
                    }
                    kernel_name_buffer[i] = '\0';
                    kernel_req.name_len = i;
                } else {
                    // Path resolution failed - just use root and strip leading /
                    kernel_req.parent_inode = 2;
                    
                    if (kernel_req.name[0] == '/') {
                        int new_len = 0;
                        for (int i = 1; i < kernel_req.name_len && i < 255; i++) {
                            kernel_name_buffer[new_len++] = kernel_name_buffer[i];
                        }
                        kernel_name_buffer[new_len] = '\0';
                        kernel_req.name_len = new_len;
                    }
                }
            }
            
            // Call write
            int8_t retcode = write(&kernel_req);
            
            // Write return value back to user space
            *ret_ptr = retcode;
            
            break;
        }

    case 3: { /* delete */
        struct EXT2DriverRequest *user_req = 
            (struct EXT2DriverRequest *)frame.cpu.general.ebx;
        int8_t *ret_ptr = (int8_t *)frame.cpu.general.ecx;
        
        struct EXT2DriverRequest kernel_req;
        char kernel_name_buffer[256];
        
        // Copy fields
        kernel_req.parent_inode = user_req->parent_inode;
        kernel_req.is_directory = user_req->is_directory;
        kernel_req.buffer_size = user_req->buffer_size;
        kernel_req.buf = user_req->buf;
        kernel_req.name_len = user_req->name_len;
        
        // Copy name string
        char *user_name_ptr = user_req->name;
        for (uint32_t i = 0; i < kernel_req.name_len && i < 255; i++) {
            kernel_name_buffer[i] = user_name_ptr[i];
        }
        kernel_name_buffer[kernel_req.name_len] = '\0';
        kernel_req.name = kernel_name_buffer;
        
        // Parse path - use path resolution
        if (kernel_req.parent_inode == 0 || 
            (kernel_req.name_len > 0 && kernel_name_buffer[0] == '/')) {
            
            // Use path resolution to find parent inode and basename
            char basename[FS_MAX_FILENAME + 1];
            uint32_t parent_inode;
            
            if (resolve_parent_and_basename(kernel_name_buffer, &parent_inode, basename)) {
                // Successfully resolved path
                kernel_req.parent_inode = parent_inode;
                
                // Copy basename back to name buffer
                int i;
                for (i = 0; basename[i] && i < FS_MAX_FILENAME; i++) {
                    kernel_name_buffer[i] = basename[i];
                }
                kernel_name_buffer[i] = '\0';
                kernel_req.name_len = i;
            } else {
                // Path resolution failed - just use root and strip leading /
                kernel_req.parent_inode = 2;
                
                if (kernel_name_buffer[0] == '/') {
                    int new_len = 0;
                    for (int i = 1; i < kernel_req.name_len && i < 255; i++) {
                        kernel_name_buffer[new_len++] = kernel_name_buffer[i];
                    }
                    kernel_name_buffer[new_len] = '\0';
                    kernel_req.name_len = new_len;
                }
            }
        }
        
        int8_t ret = (int8_t)delete(&kernel_req);
        
        *ret_ptr = ret;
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
        case 8: /* clear screen */
            framebuffer_clear();
            fb_cursor_row = 0;
            fb_cursor_col = 0;
            framebuffer_set_cursor(0, 0);
            break;
        case 10: { /* exit syscall */
            struct ProcessControlBlock *current_pcb = process_get_current_running_pcb_pointer();
            if (current_pcb != NULL) {
                uint32_t pid = current_pcb->metadata.pid;
                process_destroy(pid);
                current_pcb->state = PROCESS_STATE_INACTIVE;
                scheduler_switch_to_next_process();
            } else {
                while (1) { __asm__ volatile("hlt"); }
            }
            break;
        }
    }
}
