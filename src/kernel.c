// src/kernel.c
#include <stdint.h>
#include <stdbool.h>

#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/graphics/graphics.h"
#include "header/text/framebuffer.h"
#include "header/text/video_player.h"
#include "header/idt.h"
#include "header/interrupt.h"
#include "header/keyboard.h"
#include "header/driver/speaker.h"
#include "header/filesystem/ext2.h"
#include "header/memory/paging.h"
#include "header/process/process.h"
#include "header/process/environment.h"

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
    
    // 3) Play Bad Apple ASCII video at boot (before graphics init, in text mode)
    play_ascii_video(0, 0, 0x0F);  // row=0, col=0, white color
    
    // 4) Activate keyboard interrupt
    keyboard_init();
    
    // 5) Initialize speaker
    speaker_init();

    // 5) Initialize VGA Mode 13h with wallpaper
    initialize_vga();
    clear_screen();
    swap_buffer();
    
    // 6) Enable graphics mode for framebuffer
    framebuffer_enable_graphics_mode();
    
    // 7) Initialize framebuffer
    fb_scrollback_init();
    framebuffer_set_cursor(0, 0);
    
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "malam_keOS_ini - kernel online\n", 0x0F);
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[kbd] init OK\n", 0x0A);
    
    // Play startup melody (Windows XP-style chime)
    speaker_play(523);  // C5
    for (volatile uint32_t i = 0; i < 100000000; i++);
    speaker_stop();
    for (volatile uint32_t i = 0; i < 500000; i++);
    
    speaker_play(659);  // E5
    for (volatile uint32_t i = 0; i < 100000000; i++);
    speaker_stop();
    for (volatile uint32_t i = 0; i < 500000; i++);
    
    speaker_play(784);  // G5
    for (volatile uint32_t i = 0; i < 100000000; i++);
    speaker_stop();
    for (volatile uint32_t i = 0; i < 500000; i++);
    
    speaker_play(1047); // C6
    for (volatile uint32_t i = 0; i < 140000000; i++);
    speaker_stop();
    
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[speaker] startup melody complete\n", 0x0A);
    

    // 5) Initialize filesystem
    const uint32_t FS_TOTAL_BLOCKS = 32768u; // 16MiB
    const uint32_t FS_TOTAL_INODES = 1024u;
    if (ext2_mount())
    {
        // fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] mount OK\n", 0x0A);
    }
    else
    {
        // fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] mount not found, formatting...\n", 0x0E);
        // if (initialize_filesystem_ext2(FS_TOTAL_BLOCKS, FS_TOTAL_INODES))
        initialize_filesystem_ext2(FS_TOTAL_BLOCKS, FS_TOTAL_INODES);
        //     fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] format + mount OK\n", 0x0A);
        // else
        //     fb_puts(&fb_cursor_row, &fb_cursor_col, "[fs] ERROR init\n", 0x0C);
    }
    
    // 6) Setup TSS
    gdt_install_tss();
    set_tss_register();
    
    // 7) Initialize environment variables
    env_init();
    
    // 8) Write shell into memory - create init process (Process 0)
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] creating init process (shell)...\n", 0x0E);
    
    struct EXT2DriverRequest request = {
        .buf = (uint8_t*) 0,
        .name = "shell",
        .name_len = 5,
        .parent_inode = 2,
        .buffer_size = 0x100000,  // 1 MB
    };
    
    // Set TSS.esp0 for interprivilege interrupt
    set_tss_kernel_current_stack();
    
    // Create init process and execute it
    int32_t init_pid = process_create_user_process(request);
    
    if (init_pid < 0) {
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] FAILED to create init process: ", 0x0C);
        fb_put_hex(&fb_cursor_row, &fb_cursor_col, init_pid, 0x0C);
        fb_puts(&fb_cursor_row, &fb_cursor_col, "\n", 0x0C);
        while (1) __asm__ volatile("hlt");
    }
    
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] init process created (PID=", 0x0A);
    // fb_put_hex(&fb_cursor_row, &fb_cursor_col, init_pid, 0x0A);
    // fb_puts(&fb_cursor_row, &fb_cursor_col, ")\n", 0x0A);
    
    // 8) Initialize scheduler (activate timer interrupt)
    extern void scheduler_init(void);
    scheduler_init();
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[scheduler] timer interrupt activated\n", 0x0B);
    
    // 9) Switch to init process (does not return)
    // NOTE: Scheduler will be enabled inside scheduler_switch_to_next_process()
    // fb_puts(&fb_cursor_row, &fb_cursor_col, "[process] switching to init process...\n", 0x0E);
    
    extern void scheduler_switch_to_next_process(void);
    scheduler_switch_to_next_process();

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
