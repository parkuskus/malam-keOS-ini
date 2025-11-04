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

// ==== helper tulis teks ke framebuffer ====
static void fb_puts(uint8_t *r, uint8_t *c, const char *s, uint8_t attr)
{
    while (*s)
    {
        char ch = *s++;
        if (ch == '\n')
        {
            *c = 0; // <- penting: reset ke kolom 0
            (*r)++;
        }
        else
        {
            framebuffer_write(*r, *c, ch, attr, 0x00);
            if (++(*c) >= VGA_COLS)
            {
                *c = 0;
                (*r)++;
            }
        }

        // SCROLL bila melewati layar
        if (*r >= VGA_ROWS)
        {
            fb_scroll_up(1);
            *r = VGA_ROWS - 1;
        }
    }
    framebuffer_set_cursor(*r, *c);
}

// ===== helper: cari inode anak bernama `name` di dalam direktori `parent_ino`
// static bool find_child_inode(uint32_t parent_ino, const char *name, uint8_t name_len, uint32_t *out_ino) {
//     struct Ext2DirEntry buf[128];
//     struct EXT2DriverRequest rq = {0};
//     rq.parent_inode = parent_ino;
//     rq.buf = buf;
//     rq.buffer_size = sizeof(buf);

//     int32_t rc = read_directory(&rq);
//     if (rc != 0) return false;

//     for (uint32_t i=0; i< (sizeof(buf)/sizeof(buf[0])); i++) {
//         if (buf[i].inode == 0) continue;
//         if (buf[i].name_len != name_len) continue;
//         bool same = true;
//         for (uint8_t k=0; k<name_len; k++) {
//             if (buf[i].name[k] != name[k]) { same = false; break; }
//         }
//         if (same) { *out_ino = buf[i].inode; return true; }
//     }
//     return false;
// }

// // === UJI SPEK 2.6 (9 skenario) ===
// static void fs_spec_checks(uint8_t *row, uint8_t *col) {
//     struct EXT2DriverRequest rq; int32_t rc;
//     fb_puts(row,col,"[spec] begin 2.6 checks\n",0x0B);

//     // 1) mkdir /x -> 0 | 1
//     fb_puts(row,col,"[1start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){.parent_inode=2,.name="x",.name_len=1,.is_directory=true};
//     rc = write(&rq);
//     fb_puts(row,col,"[1done]\n",0x0E);
//     fb_puts(row,col, (rc==0||rc==1) ? "[1] mkdir /x -> OK (0|1)\n" : "[1] mkdir /x -> FAIL\n",
//             (rc==0||rc==1)?0x0A:0x0C);

//     // --- DEBUG: dump isi root setelah mkdir /x ---
//     {
//         struct Ext2DirEntry d[16]={0};
//         struct EXT2DriverRequest drq={0};
//         drq.parent_inode=2; drq.buf=d; drq.buffer_size=sizeof d;
//         int32_t drc = read_directory(&drq);
//         fb_puts(row,col, drc==0?"[dbg] / entries: ":"[dbg] readdir fail\n", 0x0E);
//         if (drc==0){
//             for(int i=0;i<16;i++){
//                 if(!d[i].inode) continue;
//                 char nm[FS_MAX_FILENAME+1];
//                 for(int k=0;k<d[i].name_len && k<FS_MAX_FILENAME;k++) nm[k]=d[i].name[k];
//                 nm[d[i].name_len]=0;
//                 fb_puts(row,col," [",0x07);
//                 fb_puts(row,col,nm,0x0F);
//                 fb_puts(row,col,"]",0x07);
//             }
//             fb_puts(row,col,"\n",0x07);
//         }
//     }
//     // --- END DEBUG ---

//     // resolve inode(/x) dari root
//     uint32_t ino_x = 0;
//     if (!find_child_inode(2, "x", 1, &ino_x)) {
//         fb_puts(row,col,"[!] cannot find inode of /x\n",0x0C);
//         return;
//     }

//     // 2) write /x/a "abc" -> 0 | 1
//     const char *s="abc";
//     fb_puts(row,col,"[2start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){
//         .parent_inode=ino_x, .name="a", .name_len=1,
//         .is_directory=false, .buf=(void*)s, .buffer_size=3
//     };
//     rc = write(&rq);
//     fb_puts(row,col,"[2done]\n",0x0E);
//     fb_puts(row,col, (rc==0||rc==1) ? "[2] write /x/a -> OK (0|1)\n" : "[2] write /x/a -> FAIL\n",
//             (rc==0||rc==1)?0x0A:0x0C);

//     // 3) read /x/a 8B -> 0 (isi "abc")
//     char b8[8]={0};
//     fb_puts(row,col,"[3start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){
//         .parent_inode=ino_x, .name="a", .name_len=1,
//         .buf=b8, .buffer_size=sizeof b8
//     };
//     rc = read(&rq);
//     fb_puts(row,col,"[3done]\n",0x0E);
//     if (rc==0) { fb_puts(row,col,"[3] read /x/a -> 0, got: ",0x0A); fb_puts(row,col,b8,0x0F); fb_puts(row,col,"\n",0x0F); }
//     else fb_puts(row,col,"[3] read /x/a -> FAIL\n",0x0C);

//     // 4) read /x/a 2B -> 2
//     char b2[2];
//     fb_puts(row,col,"[4start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){
//         .parent_inode=ino_x, .name="a", .name_len=1,
//         .buf=b2, .buffer_size=sizeof b2
//     };
//     rc = read(&rq);
//     fb_puts(row,col,"[4done]\n",0x0E);
//     fb_puts(row,col, rc==2 ? "[4] read small -> 2 (OK)\n" : "[4] read small -> FAIL\n", rc==2?0x0A:0x0C);

//     // 5) readdir pada file -> 1
//     struct Ext2DirEntry ents1[4];
//     fb_puts(row,col,"[5start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){
//         .parent_inode=ino_x, .name="a", .name_len=1,
//         .buf=ents1, .buffer_size=sizeof ents1
//     };
//     rc = read_directory(&rq);
//     fb_puts(row,col,"[5done]\n",0x0E);
//     fb_puts(row,col, rc==1 ? "[5] readdir on file -> 1 (OK)\n" : "[5] readdir on file -> FAIL\n", rc==1?0x0A:0x0C);

//     // 6) readdir /x buffer kecil -> 2
//     struct Ext2DirEntry one[1];
//     fb_puts(row,col,"[6start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){
//         .parent_inode=2, .name="x", .name_len=1,
//         .buf=one, .buffer_size=sizeof one
//     };
//     rc = read_directory(&rq);
//     fb_puts(row,col,"[6done]\n",0x0E);
//     fb_puts(row,col, rc==2 ? "[6] readdir small -> 2 (OK)\n" : "[6] readdir small -> FAIL\n", rc==2?0x0A:0x0C);

//     // 7) delete /x (non-empty) -> 2
//     fb_puts(row,col,"[7start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){ .parent_inode=2, .name="x", .name_len=1 };
//     rc = delete(&rq);
//     fb_puts(row,col,"[7done]\n",0x0E);
//     fb_puts(row,col, rc==2 ? "[7] delete /x (non-empty) -> 2 (OK)\n" : "[7] delete /x -> FAIL\n", rc==2?0x0A:0x0C);

//     // 8) delete /x/a -> 0, lalu delete /x -> 0
//     fb_puts(row,col,"[8astart]\n",0x0E);
//     rq=(struct EXT2DriverRequest){ .parent_inode=ino_x, .name="a", .name_len=1 };
//     rc = delete(&rq);
//     fb_puts(row,col,"[8adone]\n",0x0E);
//     fb_puts(row,col, rc==0 ? "[8a] delete /x/a -> 0 (OK)\n" : "[8a] delete /x/a -> FAIL\n", rc==0?0x0A:0x0C);

//     fb_puts(row,col,"[8bstart]\n",0x0E);
//     rq=(struct EXT2DriverRequest){ .parent_inode=2, .name="x", .name_len=1 };
//     rc = delete(&rq);
//     fb_puts(row,col,"[8bdone]\n",0x0E);
//     fb_puts(row,col, rc==0 ? "[8b] delete /x -> 0 (OK)\n" : "[8b] delete /x -> FAIL\n", rc==0?0x0A:0x0C);

//     // 9) delete /nope.txt -> 3
//     fb_puts(row,col,"[9start]\n",0x0E);
//     rq=(struct EXT2DriverRequest){ .parent_inode=2, .name="nope.txt", .name_len=8 };
//     rc = delete(&rq);
//     fb_puts(row,col,"[9done]\n",0x0E);
//     fb_puts(row,col, rc==3 ? "[9] delete /nope.txt -> 3 (OK)\n" : "[9] delete /nope.txt -> FAIL\n", rc==3?0x0A:0x0C);

//     fb_puts(row,col,"[spec] end\n\n",0x0B);
// }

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
    uint8_t row = 0, col = 0;
    fb_puts(&row, &col, "malam_keOS_ini - kernel online\n", 0x0F);

    // 3) Keyboard (unmask IRQ1)
    keyboard_init();
    __asm__ volatile("sti");
    fb_puts(&row, &col, "[kbd] init OK\n", 0x0A);

    // 4) Filesystem: mount atau format+mount
    const uint32_t FS_TOTAL_BLOCKS = 32768u; // 16MiB
    const uint32_t FS_TOTAL_INODES = 1024u;
    if (ext2_mount())
    {
        fb_puts(&row, &col, "[fs] mount OK\n", 0x0A);
    }
    else
    {
        fb_puts(&row, &col, "[fs] mount not found, formatting...\n", 0x0E);
        if (initialize_filesystem_ext2(FS_TOTAL_BLOCKS, FS_TOTAL_INODES))
            fb_puts(&row, &col, "[fs] format + mount OK\n", 0x0A);
        else
            fb_puts(&row, &col, "[fs] ERROR init\n", 0x0C);
    }

    // 5) Jalankan uji spesifikasi 2.6
    // fs_spec_checks(&row, &col);

    // 6) (Optional) Testing Paging
    /*
    fb_puts(&row, &col, "Paging test start...\n", 0x0F);
    if (paging_allocate_check(4 * 1024 * 1024))
        fb_puts(&row, &col, "[OK] paging_allocate_check()\n", 0x0A);
    else
        fb_puts(&row, &col, "[FAIL] paging_allocate_check()\n", 0x0C);

    if (paging_allocate_user_page_frame(&_paging_kernel_page_directory, (void *)0x400000))
        fb_puts(&row, &col, "[OK] paging_allocate_user_page_frame()\n", 0x0A);
    else
        fb_puts(&row, &col, "[FAIL] paging_allocate_user_page_frame()\n", 0x0C);

    if (paging_free_user_page_frame(&_paging_kernel_page_directory, (void *)0x400000))
        fb_puts(&row, &col, "[OK] paging_free_user_page_frame()\n", 0x0A);
    else
        fb_puts(&row, &col, "[FAIL] paging_free_user_page_frame()\n", 0x0C);

    fb_puts(&row, &col, "Paging test done.\n\n", 0x0F);
    */

    /* === [BARU] 7) Setup User Mode Execution === */
    fb_puts(&row, &col, "[exec] preparing user mode...\n", 0x0E);

    // Pasang TSS descriptor ke GDT dan set register
    gdt_install_tss();
    set_tss_register();

    // Alokasikan 4 MiB pertama untuk user program
    if (paging_allocate_user_page_frame(&_paging_kernel_page_directory, (void *)0x400000))
        fb_puts(&row, &col, "[exec] user page mapped @0x400000\n", 0x0A);
    else
        fb_puts(&row, &col, "[exec] FAILED map user page\n", 0x0C);

    // Baca program 'shell' dari filesystem ke alamat 0x400000
    struct EXT2DriverRequest user_req = {
        .buf = (uint8_t *)0x400000, // lokasi load di mem virtual
        .name = "shell",
        .name_len = 5,
        .parent_inode = 2,       // root directory
        .buffer_size = 0x100000, // 1 MiB
        .is_directory = false};

    int32_t read_status = read(&user_req);
    if (read_status == 0)
        fb_puts(&row, &col, "[exec] shell loaded OK\n", 0x0A);
    else
        fb_puts(&row, &col, "[exec] shell read FAILED\n", 0x0C);

    // Set kernel stack pada TSS sebelum berpindah ke user
    set_tss_kernel_current_stack();

    fb_puts(&row, &col, "[exec] jumping to user mode...\n", 0x0E);

    // Lompat ke user mode (one-way jump)
    kernel_execute_user_program((void *)0x400000);

    fb_puts(&row, &col, "[exec] returned from user mode?!\n", 0x0C);

    /* === [AKHIR TAMBAHAN] === */

    // 8) Masuk loop keyboard (backup jika tidak lompat)
    fb_puts(&row, &col, ">> Ready. Ketik di sini...\n", 0x07);
    framebuffer_set_cursor(row, col);
    while (true)
    {
        char ch;
        if (keyboard_read_char(&ch))
        {
            if (ch == '\n')
            {
                row++;
                col = 0;
            }
            else if (ch == '\b')
            {
                if (col > 0)
                {
                    col--;
                    framebuffer_write(row, col, ' ', 0x0F, 0x00);
                }
            }
            else if (ch == '\t')
            {
                for (int i = 0; i < 4; i++)
                {
                    framebuffer_write(row, col, ' ', 0x0F, 0x00);
                    if (++col >= VGA_COLS)
                    {
                        col = 0;
                        row++;
                    }
                }
            }
            else
            {
                framebuffer_write(row, col, ch, 0x0F, 0x00);
                if (++col >= VGA_COLS)
                {
                    col = 0;
                    row++;
                }
            }

            if (row >= VGA_ROWS)
            {
                fb_scroll_up(1);
                row = VGA_ROWS - 1;
            }

            framebuffer_set_cursor(row, col);
        }
    }
}
