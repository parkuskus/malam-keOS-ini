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

extern void load_gdt(struct GDTR*);

// ==== helper tulis teks ke framebuffer ====
static void fb_puts(uint8_t *r, uint8_t *c, const char *s, uint8_t attr) {
    while (*s) {
        char ch = *s++;
        if (ch == '\n') { (*r)++; *c = 0; }
        else {
            framebuffer_write(*r, *c, ch, attr, 0x00);
            if (++(*c) >= 80) { *c = 0; (*r)++; }
        }
    }
    framebuffer_set_cursor(*r, *c);
}

// ==== TEST SUITE: CRUD + negative cases (ringkas, non-blocking) ====
static void fs_run_full_suite(uint8_t *row, uint8_t *col) {
    struct EXT2DriverRequest rq;
    int32_t rc;

    fb_puts(row,col,"[suite] START (about to test...)\n",0x0B);

    // 1) mkdir /docs (OK pertama, EEXIST run berikutnya)
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode = 2; rq.name="docs"; rq.name_len=4; rq.is_directory=true;
    rc = write(&rq);
    fb_puts(row,col, (rc==0) ? "mkdir /docs -> OK\n" :
                          (rc==1) ? "mkdir /docs -> EEXIST (OK run kedua)\n" :
                                    "mkdir /docs -> FAIL\n", (rc==0||rc==1)?0x0A:0x0C);

    // 2) create+write /hello.txt (pakai ukuran string yang benar)
    const char *msg = "Halo IF2130!\nEXT2-IF2130 CRUD test.\n";
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
    rq.is_directory=false; rq.buf=(void*)msg;
    // panjang tepat 36 byte; boleh juga strlen_local(msg) kalau kamu expose
    rq.buffer_size=36u;
    rc = write(&rq);
    fb_puts(row,col, (rc==0) ? "create/write /hello.txt -> OK\n" :
                          (rc==1) ? "create/write /hello.txt -> EEXIST (OK run kedua)\n" :
                                    "create/write /hello.txt -> FAIL\n", (rc==0||rc==1)?0x0A:0x0C);

    // 3) read /hello.txt (buffer cukup)
    char buf_ok[128]; for (int i=0;i<128;i++) buf_ok[i]=0;
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
    rq.buf=buf_ok; rq.buffer_size=sizeof(buf_ok);
    rc = read(&rq);
    if (rc==0) { fb_puts(row,col,"read /hello.txt -> OK : ",0x0A); fb_puts(row,col,buf_ok,0x0F); }
    else       { fb_puts(row,col,"read /hello.txt -> FAIL\n",0x0C); }

    // 4) read /hello.txt (buffer kurang) => 2
    char buf_small[8];
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
    rq.buf=buf_small; rq.buffer_size=sizeof(buf_small);
    rc = read(&rq);
    fb_puts(row,col, (rc==2) ? "read small buffer -> 2 (OK)\n" : "read small buffer -> FAIL\n", (rc==2)?0x0A:0x0C);

    // 5) readdir pada file => 1
    struct Ext2DirEntry ents[16];
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
    rq.buf=ents; rq.buffer_size=sizeof(ents);
    rc = read_directory(&rq);
    fb_puts(row,col, (rc==1) ? "readdir on file -> 1 (OK)\n" : "readdir on file -> FAIL\n", (rc==1)?0x0A:0x0C);

    // 6) readdir root => 0
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.buf=ents; rq.buffer_size=sizeof(ents);
    rc = read_directory(&rq);
    fb_puts(row,col, (rc==0) ? "readdir / -> OK\n" : "readdir / -> FAIL\n", (rc==0)?0x0A:0x0C);

    // 7) delete folder non-empty => 2
    fb_puts(row,col,"[7a] recreate /docs...\n",0x0E);
    // buat /docs dulu (kalau belum ada dari step 1)
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="docs"; rq.name_len=4; rq.is_directory=true;
    write(&rq); // buat /docs lagi jika sudah dihapus
    
    fb_puts(row,col,"[7b] create /docs/a.txt...\n",0x0E);
    // buat isi /docs
    bool created = ext2_create_file("/docs/a.txt");
    fb_puts(row,col, created ? "[7c] created OK\n" : "[7c] create FAILED\n", created?0x0A:0x0C);
    
    if (created) {
        fb_puts(row,col,"[7d] write to a.txt...\n",0x0E);
        bool written = ext2_write_file("/docs/a.txt", "isi", 3, 0);
        fb_puts(row,col, written ? "[7e] write OK\n" : "[7e] write FAILED\n", written?0x0A:0x0C);
    }
    
    fb_puts(row,col,"[7f] delete /docs (should fail)...\n",0x0E);
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="docs"; rq.name_len=4;
    rc = delete(&rq);
    fb_puts(row,col, (rc==2) ? "delete /docs (non-empty) -> 2 (OK)\n" : "delete /docs (non-empty) -> FAIL\n", (rc==2)?0x0A:0x0C);

    // 8) kosongkan lalu delete => 0
    if (ext2_delete("/docs/a.txt")) {
        fb_puts(row,col, "delete /docs/a.txt -> OK\n", 0x0A);
    }
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="docs"; rq.name_len=4;
    rc = delete(&rq);
    fb_puts(row,col, (rc==0) ? "delete /docs (empty) -> OK\n" : "delete /docs (empty) -> FAIL\n", (rc==0)?0x0A:0x0C);

    // 9) delete file tidak ada => 1
    rq = (struct EXT2DriverRequest){0};
    rq.parent_inode=2; rq.name="nope.txt"; rq.name_len=8;
    rc = delete(&rq);
    fb_puts(row,col, (rc==1) ? "delete nope.txt -> 1 (OK)\n" : "delete nope.txt -> FAIL\n", (rc==1)?0x0A:0x0C);

    fb_puts(row,col,"[suite] END\n\n",0x0B);
}

void kernel_setup(void) {
    // 0) GDT
    gdt_init();
    load_gdt(&_gdt_gdtr);

    // 1) PIC + IDT
    pic_remap();
    initialize_idt();

    // 2) Layar
    framebuffer_clear();
    uint8_t row = 0, col = 0;
    fb_puts(&row, &col, "malam_keOS_ini - kernel online\n", 0x0F);

    // 3) Keyboard (unmask IRQ1)
    keyboard_init();
    __asm__ volatile ("sti");
    fb_puts(&row, &col, "[kbd] init OK\n", 0x0A);
    
    // 4) Enable interrupts (baru setelah IDT & kbd siap)
    __asm__ volatile ("sti");

    // 5) Filesystem: mount atau format+mount
    const uint32_t FS_TOTAL_BLOCKS = 32768u; // 16MiB (ganti 8192u kalau 4MiB)
    const uint32_t FS_TOTAL_INODES = 1024u;
    if (ext2_mount()) {
        fb_puts(&row, &col, "[fs] mount OK\n", 0x0A);
    } else {
        fb_puts(&row, &col, "[fs] mount not found, formatting...\n", 0x0E);
        if (initialize_filesystem_ext2(FS_TOTAL_BLOCKS, FS_TOTAL_INODES))
            fb_puts(&row, &col, "[fs] format + mount OK\n", 0x0A);
        else
            fb_puts(&row, &col, "[fs] ERROR init\n", 0x0C);
    }

    // 6) Jalankan suite cepat, lalu MASUK LOOP
    fs_run_full_suite(&row, &col);
    fb_puts(&row, &col, ">> Ready. Ketik di sini...\n", 0x07);
    framebuffer_set_cursor(row, col);

    // 7) Main loop: echo keyboard (pasti dieksekusi)
    while (true) {
        char ch;
        if (keyboard_read_char(&ch)) {
            if (ch == '\n') { row++; col = 0; }
            else if (ch == '\b') {
                if (col > 0) {
                    col--;
                    framebuffer_write(row, col, ' ', 0x0F, 0x00);
                }
            } else if (ch == '\t') {
                for (int i = 0; i < 4; i++) {
                    framebuffer_write(row, col, ' ', 0x0F, 0x00);
                    if (++col >= 80) { col = 0; row++; }
                }
            } else {
                framebuffer_write(row, col, ch, 0x0F, 0x00);
                if (++col >= 80) { col = 0; row++; }
            }
            framebuffer_set_cursor(row, col);
        }
        // idle spot
    }
}
