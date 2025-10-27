#include <stdint.h>
#include <stdbool.h>
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/idt.h"
#include "header/interrupt.h"
#include "header/keyboard.h"
#include "header/filesystem/ext2.h"

extern void load_gdt(struct GDTR*);

/* kandidat ukuran disk (blok 512B):
   - 16 MiB  -> 32768 blocks
   - 4  MiB  -> 8192  blocks  */
#define FS_CANDIDATE_BLOCKS_0   32768u
#define FS_CANDIDATE_BLOCKS_1   8192u
#define FS_TOTAL_INODES_DEFAULT 1024u

/* Helper kecil nulis string ke framebuffer dengan tracking cursor */
static void fb_puts(uint8_t *row, uint8_t *col, const char *s, uint8_t attr) {
    while (*s) {
        char c = *s++;
        if (c == '\n') { (*row)++; *col = 0; }
        else {
            framebuffer_write(*row, *col, c, attr, 0x00);
            if (++(*col) >= 80) { *col = 0; (*row)++; }
        }
    }
    framebuffer_set_cursor(*row, *col);
}

/* Kernel entry */
void kernel_setup(void) {
    /* ==== 1) Low-level setup ==== */
    gdt_init();                 // kalau kamu memang punya gdt_init()
    load_gdt(&_gdt_gdtr);       // muat GDTR + segment selector

    pic_remap();                // remap PIC ke 0x20 & 0x28
    initialize_idt();           // isi IDT & lidt
    __asm__ volatile ("sti");   // enable interrupts (IF=1)

    /* ==== 2) Driver init ==== */
    keyboard_init();            // unmask IRQ1 (keyboard)

    /* ==== 3) UI awal ==== */
    framebuffer_clear();
    uint8_t row = 0, col = 0;
    const char *banner =
        "now-playing: malam_keOS_ini\n"
        "athilla ganteng\n";
    fb_puts(&row, &col, banner, 0x0F);

    /* ==== 4) Filesystem init (EXT2-IF2130) ==== */
    bool fs_ok = false;

    // Coba mount dulu (kalau sudah ada FS sebelumnya)
    if (ext2_mount()) {
        fb_puts(&row, &col, "[FS] mount: OK\n", 0x0A);
        fs_ok = true;
    } else {
        fb_puts(&row, &col, "[FS] mount: not found, formatting...\n", 0x0E);

        // Coba format + mount dengan 16MiB (32768 blocks)
        if (initialize_filesystem_ext2(FS_CANDIDATE_BLOCKS_0, FS_TOTAL_INODES_DEFAULT)) {
            fb_puts(&row, &col, "[FS] format 16MiB + mount: OK\n", 0x0A);
            fs_ok = true;
        } else
        // fallback 4MiB (8192 blocks)
        if (initialize_filesystem_ext2(FS_CANDIDATE_BLOCKS_1, FS_TOTAL_INODES_DEFAULT)) {
            fb_puts(&row, &col, "[FS] format 4MiB + mount: OK\n", 0x0A);
            fs_ok = true;
        } else {
            fb_puts(&row, &col, "[FS] ERROR: initialize failed\n", 0x0C);
        }
    }

    if (fs_ok)
        fb_puts(&row, &col, "[FS] ready.\n\n", 0x0A);

    /* ==== 5) Main loop: echo input ke layar ==== */
    framebuffer_set_cursor(row, col);
    while (true) {
        char c;
        if (keyboard_read_char(&c)) {
            if (c == '\n') {
                row++; col = 0;
            } else if (c == '\b') {
                if (col > 0) {
                    col--;
                    framebuffer_write(row, col, ' ', 0x0F, 0x00);
                }
            } else if (c == '\t') {
                for (int i = 0; i < 4; i++) {
                    framebuffer_write(row, col, ' ', 0x0F, 0x00);
                    if (++col >= 80) { col = 0; row++; }
                }
            } else {
                framebuffer_write(row, col, c, 0x0F, 0x00);
                if (++col >= 80) { col = 0; row++; }
            }
            framebuffer_set_cursor(row, col);
        }
        /* tempat buat hal lain (polling/scheduler dummy) */
    }
}
