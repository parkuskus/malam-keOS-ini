#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

#define VGA_ADDR ((volatile uint16_t *)0xC00B8000)
#define VGA_COLS 80
#define VGA_ROWS 25

// attr default kalau mau ngebersihin baris (putih di atas hitam)
#define ATTR_DEFAULT 0x0F

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    uint16_t pos = r * 80 + c;

    out(CURSOR_PORT_CMD, 0x0E);
    out(CURSOR_PORT_DATA, (uint8_t)(pos >> 8));

    out(CURSOR_PORT_CMD, 0x0F);
    out(CURSOR_PORT_DATA, (uint8_t)(pos & 0xFF));
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    uint16_t index = row * 80 + col;
    uint8_t attribute = (bg << 4) | (fg & 0x0F);

    FRAMEBUFFER_MEMORY_OFFSET[index * 2]     = (uint8_t) c;
    FRAMEBUFFER_MEMORY_OFFSET[index * 2 + 1] = attribute;
}

void framebuffer_clear(void) {
    for (uint16_t i = 0; i < 80 * 25; i++) {
        FRAMEBUFFER_MEMORY_OFFSET[i * 2]     = ' ';   
        FRAMEBUFFER_MEMORY_OFFSET[i * 2 + 1] = 0x07;  
    }
}

void fb_scroll_up(uint8_t lines)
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

// Shared cursor state for all prints
uint8_t fb_cursor_row = 0;
uint8_t fb_cursor_col = 0;

// Kernel-side print routine
void fb_puts(uint8_t *row, uint8_t *col, const char *str, uint8_t color) {
    for (; *str; str++) {
        if (*str == '\n') {
            (*row)++;
            *col = 0;
        } else if (*str == '\b') {
            if (*col > 0) {
                (*col)--;
                framebuffer_write(*row, *col, ' ', 0x0F, 0x00);
            }
        } else if (*str == '\t') {
            for (int i = 0; i < 4; i++) {
                framebuffer_write(*row, *col, ' ', color, 0x0);
                if (++(*col) >= VGA_COLS) {
                    *col = 0;
                    (*row)++;
                }
            }
        } else {
            framebuffer_write(*row, *col, *str, color, 0x0);
            (*col)++;
            if (*col >= VGA_COLS) {
                *col = 0;
                (*row)++;
            }
        }
        
        if (*row >= VGA_ROWS) {
            fb_scroll_up(1);
            *row = VGA_ROWS - 1;
        }
    }
    framebuffer_set_cursor(*row, *col);
}

void fb_put_hex(uint8_t *row, uint8_t *col, uint32_t val, uint8_t attr)
{
    static const char *hex = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        char c = hex[(val >> (i * 4)) & 0xF];
        framebuffer_write(*row, *col, c, attr, 0);
        if (++(*col) >= 80) { *col = 0; (*row)++; }
    }
}

void puts(const char* str, uint32_t len, uint8_t color) {
    for (uint32_t i = 0; i < len; i++) {
        char c = str[i];
        if (c == '\n') {
            fb_cursor_row++;
            fb_cursor_col = 0;
        } else if (c == '\b') {
            if (fb_cursor_col > 0) {
                fb_cursor_col--;
                framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', 0x0F, 0x00);
            }
        } else if (c == '\t') {
            for (int j = 0; j < 4; j++) {
                framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', color, 0x0);
                if (++fb_cursor_col >= VGA_COLS) {
                    fb_cursor_col = 0;
                    fb_cursor_row++;
                }
            }
        } else {
            framebuffer_write(fb_cursor_row, fb_cursor_col, c, color, 0x0);
            fb_cursor_col++;
            if (fb_cursor_col >= VGA_COLS) {
                fb_cursor_col = 0;
                fb_cursor_row++;
            }
        }
        
        if (fb_cursor_row >= VGA_ROWS) {
            fb_scroll_up(1);
            fb_cursor_row = VGA_ROWS - 1;
        }
    }
    framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
}

void putchar(char c, uint8_t color) {
    if (c == '\n') {
        fb_cursor_row++;
        fb_cursor_col = 0;
    } else if (c == '\b') {
        if (fb_cursor_col > 0) {
            fb_cursor_col--;
            framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', 0x0F, 0x00);
        }
    } else if (c == '\t') {
        for (int i = 0; i < 4; i++) {
            framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', color, 0x0);
            if (++fb_cursor_col >= VGA_COLS) {
                fb_cursor_col = 0;
                fb_cursor_row++;
            }
        }
    } else {
        framebuffer_write(fb_cursor_row, fb_cursor_col, c, color, 0x0);
        fb_cursor_col++;
        if (fb_cursor_col >= VGA_COLS) {
            fb_cursor_col = 0;
            fb_cursor_row++;
        }
    }
    
    if (fb_cursor_row >= VGA_ROWS) {
        fb_scroll_up(1);
        fb_cursor_row = VGA_ROWS - 1;
    }
    
    framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
}
