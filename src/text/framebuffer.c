#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"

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

// Shared cursor state for all prints
uint8_t fb_cursor_row = 0;
uint8_t fb_cursor_col = 0;

// Kernel-side print routine
void fb_puts(uint8_t *row, uint8_t *col, const char *str, uint8_t color) {
    for (; *str; str++) {
        if (*str == '\n') {
            (*row)++;
            *col = 0;
            if (*row >= 25) *row = 0;
        } else {
            framebuffer_write(*row, *col, *str, color, 0x0);
            (*col)++;
            if (*col >= 80) {
                *col = 0;
                (*row)++;
                if (*row >= 25) *row = 0;
            }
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
            if (fb_cursor_row >= 25) fb_cursor_row = 0;
        } else {
            framebuffer_write(fb_cursor_row, fb_cursor_col, c, color, 0x0);
            fb_cursor_col++;
            if (fb_cursor_col >= 80) {
                fb_cursor_col = 0;
                fb_cursor_row++;
                if (fb_cursor_row >= 25) fb_cursor_row = 0;
            }
        }
    }
    framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
}

void putchar(char c, uint8_t color) {
    if (c == '\n') {
        fb_cursor_row++;
        fb_cursor_col = 0;
        if (fb_cursor_row >= 25) fb_cursor_row = 0;
    } else {
        framebuffer_write(fb_cursor_row, fb_cursor_col, c, color, 0x0);
        fb_cursor_col++;
        if (fb_cursor_col >= 80) {
            fb_cursor_col = 0;
            fb_cursor_row++;
            if (fb_cursor_row >= 25) fb_cursor_row = 0;
        }
    }
    framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
}