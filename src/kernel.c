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

// === UJI SPEK 2.6: jalankan 9 skenario & print RC ===
static void fs_spec_checks(uint8_t *row, uint8_t *col) {
    struct EXT2DriverRequest rq; int32_t rc;
    fb_puts(row,col,"[spec] begin 2.6 checks\n",0x0B);

    // 1) mkdir /x -> 0 | 1
    fb_puts(row,col,"[1start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x",.name_len=1,.is_directory=true};
    rc = write(&rq);
    fb_puts(row,col,"[1done]\n",0x0E);
    fb_puts(row,col, (rc==0||rc==1) ? "[1] mkdir /x -> OK (0|1)\n" : "[1] mkdir /x -> FAIL\n",
            (rc==0||rc==1)?0x0A:0x0C);

    // 2) write /x/a "abc" -> 0 | 1
    const char *s="abc";
    fb_puts(row,col,"[2start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x/a",.name_len=3,
                                  .is_directory=false,.buf=(void*)s,.buffer_size=3};
    rc = write(&rq);
    fb_puts(row,col,"[2done]\n",0x0E);
    fb_puts(row,col, (rc==0||rc==1) ? "[2] write /x/a -> OK (0|1)\n" : "[2] write /x/a -> FAIL\n",
            (rc==0||rc==1)?0x0A:0x0C);

    // 3) read /x/a 8B -> 0 & isi "abc"
    char b8[8]={0};
    fb_puts(row,col,"[3start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x/a",.name_len=3,
                                  .buf=b8,.buffer_size=sizeof b8};
    rc = read(&rq);
    fb_puts(row,col,"[3done]\n",0x0E);
    if (rc==0) { fb_puts(row,col,"[3] read /x/a -> 0, got: ",0x0A); fb_puts(row,col,b8,0x0F); fb_puts(row,col,"\n",0x0F); }
    else fb_puts(row,col,"[3] read /x/a -> FAIL\n",0x0C);

    // 4) read /x/a 2B -> 2 (buffer kurang)
    char b2[2];
    fb_puts(row,col,"[4start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x/a",.name_len=3,
                                  .buf=b2,.buffer_size=sizeof b2};
    rc = read(&rq);
    fb_puts(row,col,"[4done]\n",0x0E);
    fb_puts(row,col, rc==2 ? "[4] read small -> 2 (OK)\n" : "[4] read small -> FAIL\n", rc==2?0x0A:0x0C);

    // 5) readdir pada file -> 1 (tipe salah)
    struct Ext2DirEntry ents1[4];
    fb_puts(row,col,"[5start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x/a",.name_len=3,
                                  .buf=ents1,.buffer_size=sizeof ents1};
    rc = read_directory(&rq);
    fb_puts(row,col,"[5done]\n",0x0E);
    fb_puts(row,col, rc==1 ? "[5] readdir on file -> 1 (OK)\n" : "[5] readdir on file -> FAIL\n", rc==1?0x0A:0x0C);

    // 6) readdir /x dengan buffer 1 entry -> 2
    struct Ext2DirEntry one[1];
    fb_puts(row,col,"[6start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x",.name_len=1,
                                  .buf=one,.buffer_size=sizeof one};
    rc = read_directory(&rq);
    fb_puts(row,col,"[6done]\n",0x0E);
    fb_puts(row,col, rc==2 ? "[6] readdir small -> 2 (OK)\n" : "[6] readdir small -> FAIL\n", rc==2?0x0A:0x0C);

    // 7) delete /x saat masih ada a -> 2 (dir tak kosong)
    fb_puts(row,col,"[7start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x",.name_len=1};
    rc = delete(&rq);
    fb_puts(row,col,"[7done]\n",0x0E);
    fb_puts(row,col, rc==2 ? "[7] delete /x (non-empty) -> 2 (OK)\n" : "[7] delete /x -> FAIL\n", rc==2?0x0A:0x0C);

    // 8) delete /x/a -> 0, lalu delete /x -> 0
    fb_puts(row,col,"[8astart]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x/a",.name_len=3};
    rc = delete(&rq);
    fb_puts(row,col,"[8adone]\n",0x0E);
    fb_puts(row,col, rc==0 ? "[8a] delete /x/a -> 0 (OK)\n" : "[8a] delete /x/a -> FAIL\n", rc==0?0x0A:0x0C);

    fb_puts(row,col,"[8bstart]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x",.name_len=1};
    rc = delete(&rq);
    fb_puts(row,col,"[8bdone]\n",0x0E);
    fb_puts(row,col, rc==0 ? "[8b] delete /x -> 0 (OK)\n" : "[8b] delete /x -> FAIL\n", rc==0?0x0A:0x0C);

    // 9) delete /nope.txt -> 3 (not found)
    fb_puts(row,col,"[9start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="nope.txt",.name_len=8};
    rc = delete(&rq);
    fb_puts(row,col,"[9done]\n",0x0E);
    fb_puts(row,col, rc==3 ? "[9] delete /nope.txt -> 3 (OK)\n" : "[9] delete /nope.txt -> FAIL\n", rc==3?0x0A:0x0C);

    fb_puts(row,col,"[spec] end\n\n",0x0B);
}

// ==== TEST SUITE: CRUD + negative cases (ringkas, non-blocking) ====
// static void fs_run_full_suite(uint8_t *row, uint8_t *col) {
//     struct EXT2DriverRequest rq;
//     int32_t rc;

//     fb_puts(row,col,"[suite] START (about to test...)\n",0x0B);

//     // 1) mkdir /docs (OK pertama, EEXIST run berikutnya)
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode = 2; rq.name="docs"; rq.name_len=4; rq.is_directory=true;
//     rc = write(&rq);
//     fb_puts(row,col, (rc==0) ? "mkdir /docs -> OK\n" :
//                           (rc==1) ? "mkdir /docs -> EEXIST (OK run kedua)\n" :
//                                     "mkdir /docs -> FAIL\n", (rc==0||rc==1)?0x0A:0x0C);

//     // 2) create+write /hello.txt (pakai ukuran string yang benar)
//     const char *msg = "Halo IF2130!\nEXT2-IF2130 CRUD test.\n";
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
//     rq.is_directory=false; rq.buf=(void*)msg;
//     // panjang tepat 36 byte; boleh juga strlen_local(msg) kalau kamu expose
//     rq.buffer_size=36u;
//     rc = write(&rq);
//     fb_puts(row,col, (rc==0) ? "create/write /hello.txt -> OK\n" :
//                           (rc==1) ? "create/write /hello.txt -> EEXIST (OK run kedua)\n" :
//                                     "create/write /hello.txt -> FAIL\n", (rc==0||rc==1)?0x0A:0x0C);

//     // 3) read /hello.txt (buffer cukup)
//     char buf_ok[128]; for (int i=0;i<128;i++) buf_ok[i]=0;
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
//     rq.buf=buf_ok; rq.buffer_size=sizeof(buf_ok);
//     rc = read(&rq);
//     if (rc==0) { fb_puts(row,col,"read /hello.txt -> OK : ",0x0A); fb_puts(row,col,buf_ok,0x0F); }
//     else       { fb_puts(row,col,"read /hello.txt -> FAIL\n",0x0C); }

//     // 4) read /hello.txt (buffer kurang) => 2
//     char buf_small[8];
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
//     rq.buf=buf_small; rq.buffer_size=sizeof(buf_small);
//     rc = read(&rq);
//     fb_puts(row,col, (rc==2) ? "read small buffer -> 2 (OK)\n" : "read small buffer -> FAIL\n", (rc==2)?0x0A:0x0C);

//     // 5) readdir pada file => 1
//     struct Ext2DirEntry ents[16];
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="hello.txt"; rq.name_len=9;
//     rq.buf=ents; rq.buffer_size=sizeof(ents);
//     rc = read_directory(&rq);
//     fb_puts(row,col, (rc==1) ? "readdir on file -> 1 (OK)\n" : "readdir on file -> FAIL\n", (rc==1)?0x0A:0x0C);

//     // 6) readdir root => 0
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.buf=ents; rq.buffer_size=sizeof(ents);
//     rc = read_directory(&rq);
//     fb_puts(row,col, (rc==0) ? "readdir / -> OK\n" : "readdir / -> FAIL\n", (rc==0)?0x0A:0x0C);

//     // 7) delete folder non-empty => 2
//     fb_puts(row,col,"[7a] recreate /docs...\n",0x0E);
//     // buat /docs dulu (kalau belum ada dari step 1)
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="docs"; rq.name_len=4; rq.is_directory=true;
//     write(&rq); // buat /docs lagi jika sudah dihapus
    
//     fb_puts(row,col,"[7b] create /docs/a.txt...\n",0x0E);
//     // buat isi /docs
//     bool created = ext2_create_file("/docs/a.txt");
//     fb_puts(row,col, created ? "[7c] created OK\n" : "[7c] create FAILED\n", created?0x0A:0x0C);
    
//     if (created) {
//         fb_puts(row,col,"[7d] write to a.txt...\n",0x0E);
//         bool written = ext2_write_file("/docs/a.txt", "isi", 3, 0);
//         fb_puts(row,col, written ? "[7e] write OK\n" : "[7e] write FAILED\n", written?0x0A:0x0C);
//     }
    
//     fb_puts(row,col,"[7f] delete /docs (should fail)...\n",0x0E);
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="docs"; rq.name_len=4;
//     rc = delete(&rq);
//     fb_puts(row,col, (rc==2) ? "delete /docs (non-empty) -> 2 (OK)\n" : "delete /docs (non-empty) -> FAIL\n", (rc==2)?0x0A:0x0C);

//     // 8) kosongkan lalu delete => 0
//     if (ext2_delete("/docs/a.txt")) {
//         fb_puts(row,col, "delete /docs/a.txt -> OK\n", 0x0A);
//     }
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="docs"; rq.name_len=4;
//     rc = delete(&rq);
//     fb_puts(row,col, (rc==0) ? "delete /docs (empty) -> OK\n" : "delete /docs (empty) -> FAIL\n", (rc==0)?0x0A:0x0C);

//     // 9) delete file tidak ada => 1
//     rq = (struct EXT2DriverRequest){0};
//     rq.parent_inode=2; rq.name="nope.txt"; rq.name_len=8;
//     rc = delete(&rq);
//     fb_puts(row,col, (rc==1) ? "delete nope.txt -> 1 (OK)\n" : "delete nope.txt -> FAIL\n", (rc==1)?0x0A:0x0C);

//     fb_puts(row,col,"[suite] END\n\n",0x0B);
// }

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
    // fs_run_full_suite(&row, &col);
    fs_spec_checks(&row, &col);
    // kalau kursor sudah lewat layar, bersihin lalu reset ke (0,0)
    // if (row >= 25) { 
    //     framebuffer_clear(); 
    //     row = 0; 
    //     col = 0; 
    // }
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
