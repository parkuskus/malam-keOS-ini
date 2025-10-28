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
// ===== helper: cari inode anak bernama `name` di dalam direktori `parent_ino`
static bool find_child_inode(uint32_t parent_ino, const char *name, uint8_t name_len, uint32_t *out_ino) {
    // baca seluruh isi direktori parent
    struct Ext2DirEntry buf[128]; // harus cukup untuk root /x dsb
    struct EXT2DriverRequest rq = {0};
    rq.parent_inode = parent_ino;     // direktori yg mau dibaca
    rq.buf = buf;
    rq.buffer_size = sizeof(buf);
    // NOTE: untuk baca "parent" langsung (bukan child), biarkan name_len = 0
    int32_t rc = read_directory(&rq);
    if (rc != 0) return false;

    // cari entri bernama `name`
    for (size_t i=0; i < sizeof(buf)/sizeof(buf[0]); i++) {
        if (buf[i].inode == 0) continue;
        // bandingkan nama fixed-size (pastikan panjang cocok)
        bool same = true;
        if (buf[i].name_len != name_len) continue;
        for (uint8_t k=0; k<name_len; k++) {
            if (buf[i].name[k] != name[k]) { same = false; break; }
        }
        if (same) { *out_ino = buf[i].inode; return true; }
    }
    return false;
}

// === UJI SPEK 2.6 yang benar (gunakan basename + parent_inode tepat)
static void fs_spec_checks(uint8_t *row, uint8_t *col) {
    struct EXT2DriverRequest rq; int32_t rc;
    fb_puts(row,col,"[spec] begin 2.6 checks\n",0x0B);

    // 1) mkdir /x  -> 0 | 1
    fb_puts(row,col,"[1start]\n",0x0E);
    rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x",.name_len=1,.is_directory=true};
    rc = write(&rq);
    fb_puts(row,col,"[1done]\n",0x0E);
    fb_puts(row,col, (rc==0||rc==1) ? "[1] mkdir /x -> OK (0|1)\n" : "[1] mkdir /x -> FAIL\n",
            (rc==0||rc==1)?0x0A:0x0C);

    // --- RESOLVE inode(/x) ---
    uint32_t ino_x = 0;
    if (!find_child_inode(2, "x", 1, &ino_x)) {
        fb_puts(row,col,"[!] cannot find inode of /x\n",0x0C);
        return;
    }

    // 2) write /x/a "abc" -> 0 | 1
    const char *s="abc";
    fb_puts(row,col,"[2start]\n",0x0E);
    rq=(struct EXT2DriverRequest){
        .parent_inode=ino_x, .name="a", .name_len=1,
        .is_directory=false, .buf=(void*)s, .buffer_size=3
    };
    rc = write(&rq);
    fb_puts(row,col,"[2done]\n",0x0E);
    fb_puts(row,col, (rc==0||rc==1) ? "[2] write /x/a -> OK (0|1)\n" : "[2] write /x/a -> FAIL\n",
            (rc==0||rc==1)?0x0A:0x0C);

    // 3) read /x/a 8B -> 0 & isi "abc"
    char b8[8]={0};
    fb_puts(row,col,"[3start]\n",0x0E);
    rq=(struct EXT2DriverRequest){
        .parent_inode=ino_x, .name="a", .name_len=1,
        .buf=b8, .buffer_size=sizeof b8
    };
    rc = read(&rq);
    fb_puts(row,col,"[3done]\n",0x0E);
    if (rc==0) { fb_puts(row,col,"[3] read /x/a -> 0, got: ",0x0A); fb_puts(row,col,b8,0x0F); fb_puts(row,col,"\n",0x0F); }
    else fb_puts(row,col,"[3] read /x/a -> FAIL\n",0x0C);

    // 4) read /x/a 2B -> 2 (buffer kurang)
    char b2[2];
    fb_puts(row,col,"[4start]\n",0x0E);
    rq=(struct EXT2DriverRequest){
        .parent_inode=ino_x, .name="a", .name_len=1,
        .buf=b2, .buffer_size=sizeof b2
    };
    rc = read(&rq);
    fb_puts(row,col,"[4done]\n",0x0E);
    fb_puts(row,col, rc==2 ? "[4] read small -> 2 (OK)\n" : "[4] read small -> FAIL\n", rc==2?0x0A:0x0C);

    // 5) readdir pada FILE (/x/a) -> 1 (tipe salah)
    struct Ext2DirEntry ents1[4];
    fb_puts(row,col,"[5start]\n",0x0E);
    rq=(struct EXT2DriverRequest){
        .parent_inode=ino_x, .name="a", .name_len=1,
        .buf=ents1, .buffer_size=sizeof ents1
    };
    rc = read_directory(&rq);
    fb_puts(row,col,"[5done]\n",0x0E);
    fb_puts(row,col, rc==1 ? "[5] readdir on file -> 1 (OK)\n" : "[5] readdir on file -> FAIL\n", rc==1?0x0A:0x0C);

    // 6) readdir /x dengan buffer kecil (1 entry) -> 2
    struct Ext2DirEntry one[1];
    fb_puts(row,col,"[6start]\n",0x0E);
    rq=(struct EXT2DriverRequest){
        .parent_inode=2, .name="x", .name_len=1,   // baca /x sebagai child dari root
        .buf=one, .buffer_size=sizeof one
    };
    rc = read_directory(&rq);
    fb_puts(row,col,"[6done]\n",0x0E);
    fb_puts(row,col, rc==2 ? "[6] readdir small -> 2 (OK)\n" : "[6] readdir small -> FAIL\n", rc==2?0x0A:0x0C);

    // 7) delete /x (non-empty) -> 2
    fb_puts(row,col,"[7start]\n",0x0E);
    rq=(struct EXT2DriverRequest){ .parent_inode=2, .name="x", .name_len=1 };
    rc = delete(&rq);
    fb_puts(row,col,"[7done]\n",0x0E);
    fb_puts(row,col, rc==2 ? "[7] delete /x (non-empty) -> 2 (OK)\n" : "[7] delete /x -> FAIL\n", rc==2?0x0A:0x0C);

    // 8) delete /x/a -> 0, lalu delete /x -> 0
    fb_puts(row,col,"[8astart]\n",0x0E);
    rq=(struct EXT2DriverRequest){ .parent_inode=ino_x, .name="a", .name_len=1 };
    rc = delete(&rq);
    fb_puts(row,col,"[8adone]\n",0x0E);
    fb_puts(row,col, rc==0 ? "[8a] delete /x/a -> 0 (OK)\n" : "[8a] delete /x/a -> FAIL\n", rc==0?0x0A:0x0C);

    fb_puts(row,col,"[8bstart]\n",0x0E);
    rq=(struct EXT2DriverRequest){ .parent_inode=2, .name="x", .name_len=1 };
    rc = delete(&rq);
    fb_puts(row,col,"[8bdone]\n",0x0E);
    fb_puts(row,col, rc==0 ? "[8b] delete /x -> 0 (OK)\n" : "[8b] delete /x -> FAIL\n", rc==0?0x0A:0x0C);

    // 9) delete /nope.txt -> 3 (not found)
    fb_puts(row,col,"[9start]\n",0x0E);
    rq=(struct EXT2DriverRequest){ .parent_inode=2, .name="nope.txt", .name_len=8 };
    rc = delete(&rq);
    fb_puts(row,col,"[9done]\n",0x0E);
    fb_puts(row,col, rc==3 ? "[9] delete /nope.txt -> 3 (OK)\n" : "[9] delete /nope.txt -> FAIL\n", rc==3?0x0A:0x0C);

    fb_puts(row,col,"[spec] end\n\n",0x0B);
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
