// src/kernel.c
#include <stdint.h>
#include <stdbool.h>

#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/text/video_player.h"
#include "header/idt.h"
#include "header/interrupt.h"
#include "header/keyboard.h"
#include "header/filesystem/ext2.h"
#include "header/memory/paging.h"
#include "header/process/process.h"

extern void load_gdt(struct GDTR *);

// ==== VGA text-mode constants ====
#define VGA_COLS 80
#define VGA_ROWS 25

// attr default kalau mau ngebersihin baris (putih di atas hitam)
#define ATTR_DEFAULT 0x0F


void kernel_setup(void)
{
    // 1) Load GDT
    load_gdt(&_gdt_gdtr);
    
    // 2) Setup PIC and IDT
    pic_remap();
    initialize_idt();
    
    // 3) Activate keyboard interrupt
    keyboard_init();
    
    // 4) Initialize framebuffer
    framebuffer_clear();
    fb_scrollback_init();
    framebuffer_set_cursor(0, 0);
    
    fb_puts(&fb_cursor_row, &fb_cursor_col, "malam_keOS_ini - kernel online\n", 0x0F);
    fb_puts(&fb_cursor_row, &fb_cursor_col, "[kbd] init OK\n", 0x0A);
    
    // 5) Initialize filesystem
    const uint32_t FS_TOTAL_BLOCKS = 32768u; // 16MiB
    const uint32_t FS_TOTAL_INODES = 1024u;
    if (ext2_mount())
    {
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] mount OK\n", 0x0A);
    }
    else
    {
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] mount not found, formatting...\n", 0x0E);
        if (initialize_filesystem_ext2(FS_TOTAL_BLOCKS, FS_TOTAL_INODES))
            fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] format + mount OK\n", 0x0A);
        else
            fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] ERROR init\n", 0x0C);
    }
    
    // 6) Setup TSS
    gdt_install_tss();
    set_tss_register();
    
    // 7) Initialize scheduler (activate timer interrupt for preemptive scheduling)
    extern void scheduler_init(void);
    scheduler_init();
    fb_puts(&fb_cursor_row, &fb_cursor_col, "[scheduler] timer interrupt activated\n", 0x0B);
    
    // 8) Shell request - create init process (Process 0)
    fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] creating init process (shell)...\n", 0x0E);
    
    struct EXT2DriverRequest request = {
        .buf = (uint8_t*) 0,
        .name = "shell",
        .name_len = 5,
        .parent_inode = 2,
        .buffer_size = 0x100000,  // 1 MB
    };
    
    // Set TSS.esp0 for interprivilege interrupt
    set_tss_kernel_current_stack();
    
    // Create & execute process 0
    extern struct ProcessControlBlock _process_list[];
    int32_t init_pid = process_create_user_process(request);
    
    if (init_pid >= 0) {
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] init process created (PID=", 0x0A);
        fb_put_hex(&fb_cursor_row, &fb_cursor_col, init_pid, 0x0A);
        fb_puts(&fb_cursor_row, &fb_cursor_col, ")\n", 0x0A);
        
        // Switch to process 0's page directory
        paging_use_page_directory(_process_list[0].context.page_directory_virtual_addr);
        
        // Set process 0 to RUNNING state before jumping
        _process_list[0].state = PROCESS_STATE_RUNNING;
        
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] jumping to user mode...\n", 0x0E);
        
        // Execute user program at address 0x0
        kernel_execute_user_program((void*) 0x0);
        
        // Should never reach here
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] ERROR: returned from user mode!\n", 0x0C);
    } else {
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] FAILED to create init process: ", 0x0C);
        fb_put_hex(&fb_cursor_row, &fb_cursor_col, init_pid, 0x0C);
        fb_puts(&fb_cursor_row, &fb_cursor_col, "\n", 0x0C);
    }

    // 8) Masuk loop keyboard (backup jika tidak lompat)
    fb_puts(&fb_cursor_row, &fb_cursor_col, ">> Ready. Ketik di sini...\n", 0x07);
    framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
    while (true)
    {
        char ch;
        if (keyboard_read_char(&ch))
        {
            if (ch == '\n')
            {
                fb_cursor_row++;
                fb_cursor_col = 0;
            }
            else if (ch == '\b')
            {
                if (fb_cursor_col > 0)
                {
                    fb_cursor_col--;
                    framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', 0x0F, 0x00);
                }
            }
            else if (ch == '\t')
            {
                for (int i = 0; i < 4; i++)
                {
                    framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', 0x0F, 0x00);
                    if (++fb_cursor_col >= VGA_COLS)
                    {
                        fb_cursor_col = 0;
                        fb_cursor_row++;
                    }
                }
            }
            else
            {
                framebuffer_write(fb_cursor_row, fb_cursor_col, ch, 0x0F, 0x00);
                if (++fb_cursor_col >= VGA_COLS)
                {
                    fb_cursor_col = 0;
                    fb_cursor_row++;
                }
            }

            if (fb_cursor_row >= VGA_ROWS)
            {
                fb_scroll_up(1);
                fb_cursor_row = VGA_ROWS - 1;
            }

            framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
        }
    }
}
