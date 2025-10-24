#include <stdint.h>
#include <stdbool.h>
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/idt.h"
#include "header/interrupt.h"
#include "header/keyboard.h"

extern void load_gdt(struct GDTR*);

/* Kernel entry */
void kernel_setup(void) {
    /* ==== 1) Low-level setup ==== */
    gdt_init();                 // kalau kamu memang punya gdt_init(); kalau tidak, hapus baris ini
    load_gdt(&_gdt_gdtr);       // muat GDTR + segment selector (far jump dilakukan di ASM entry)

    pic_remap();                // remap PIC ke 0x20 & 0x28
    initialize_idt();           // isi IDT & lidt
    __asm__ volatile ("sti");   // enable interrupts (IF=1)

    /* ==== 2) Driver init ==== */
    keyboard_init();            // unmask IRQ1 (keyboard)

    /* ==== 3) UI awal ==== */
    framebuffer_clear();
    uint8_t row = 0, col = 0;
    framebuffer_set_cursor(row, col);

    /* (Opsional) tulis banner kecil */
    const char *msg = "now-playing: malam_keOS_ini\n athilla ganteng\n";
    for (const char *p = msg; *p; ++p) {
        framebuffer_write(row, col, *p, 0x0F, 0x00);
        if (*p == '\n') { row++; col = 0; }
        else { if (++col >= 80) { col = 0; row++; } }
    }
    framebuffer_set_cursor(row, col);

    /* ==== 4) Main loop: echo input ke layar ==== */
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
                /* kalau mau aman lintas-baris, bisa tambahkan logika kalau col==0 */
            } else if (c == '\t') {
                /* simple tab = 4 spasi */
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

        /* tempat buat hal lain (polling, scheduler dummy, dsb) */
    }
}
