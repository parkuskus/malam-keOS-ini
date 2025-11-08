// src/kernel.c
#include <stdint.h>
#include <stdbool.h>

#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/idt.h"
#include "header/interrupt.h"
#include "header/keyboard.h"
#include "header/filesystem/ext2.h"
#include "header/memory/paging.h"

extern void load_gdt(struct GDTR *);

// ==== VGA text-mode constants ====
#define VGA_ADDR ((volatile uint16_t *)0xB8000)
#define VGA_COLS 80
#define VGA_ROWS 25

// attr default kalau mau ngebersihin baris (putih di atas hitam)
#define ATTR_DEFAULT 0x0F

static inline void fb_scroll_up(uint8_t lines)
{
    if (lines == 0)
        return;
    if (lines > VGA_ROWS)
        lines = VGA_ROWS;

    volatile uint16_t *vram = VGA_ADDR;
    uint32_t keep = (VGA_ROWS - lines) * VGA_COLS; // jumlah sel yang “tetap”

    // geser blok atas: copy dari baris `lines` ke baris 0
    for (uint32_t i = 0; i < keep; i++)
    {
        vram[i] = vram[i + (uint32_t)lines * VGA_COLS];
    }

    // kosongkan baris terbawah yang baru
    uint16_t blank = ((uint16_t)ATTR_DEFAULT << 8) | (uint8_t)' ';
    for (uint32_t i = keep; i < (uint32_t)VGA_ROWS * VGA_COLS; i++)
    {
        vram[i] = blank;
    }
}

void kernel_setup(void)
{
    // 0) GDT
    gdt_init();
    load_gdt(&_gdt_gdtr);

    // 1) PIC + IDT
    pic_remap();
    initialize_idt();

    // 2) Layar
    framebuffer_clear();
    fb_puts(&fb_cursor_row, &fb_cursor_col, "malam_keOS_ini - kernel online\n", 0x0F);

    // 3) Keyboard (unmask IRQ1)
    keyboard_init();
    fb_puts(&fb_cursor_row, &fb_cursor_col, "[kbd] init OK\n", 0x0A);

    // 4) Filesystem: mount atau format+mount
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

    /* === [BARU] 7) Setup User Mode Execution === */
    fb_puts(&fb_cursor_row, &fb_cursor_col, "[exec] preparing user mode...\n", 0x0E);

    // Pasang TSS descriptor ke GDT dan set register
    gdt_install_tss();
    set_tss_register();

    // Alokasikan 4 MiB pertama untuk user program
    if (paging_allocate_user_page_frame(&_paging_kernel_page_directory, (void *)0x0))
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[exec] user page mapped @0x000000\n", 0x0A);
    else
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[exec] FAILED map user page\n", 0x0C);

    // Baca program 'shell' dari filesystem ke alamat 0x400000
    struct EXT2DriverRequest user_req = {
        .buf = (uint8_t *)0x0, // lokasi load di mem virtual
        .name = "shell",
        .name_len = 5,
        .parent_inode = 2,       // root directory
        .buffer_size = 0x100000, // 1 MiB
        .is_directory = false};

    int32_t read_status = read(&user_req);
    if (read_status == 0)
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[exec] shell loaded OK\n", 0x0A);
    else
        fb_puts(&fb_cursor_row, &fb_cursor_col, "[exec] shell read FAILED\n", 0x0C);

    // Set kernel stack pada TSS sebelum berpindah ke user
    set_tss_kernel_current_stack();

    fb_puts(&fb_cursor_row, &fb_cursor_col, "[exec] jumping to user mode...\n", 0x0E);

    // Lompat ke user mode (one-way jump)
    kernel_execute_user_program((void *)0x000000);

    fb_puts(&fb_cursor_row, &fb_cursor_col, "[exec] returned from user mode?!\n", 0x0C);

    /* === [AKHIR TAMBAHAN] === */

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
