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

// Scrollback buffer: stores SCROLLBACK_LINES * VGA_WIDTH cells (char + attr)
static uint16_t scrollback_buffer[SCROLLBACK_LINES * VGA_WIDTH];
static uint32_t current_line = 0;  // Current line being written in circular buffer
static uint32_t view_offset = 0;   // How many lines scrolled back (0 = latest)
static uint8_t last_saved_row = 0; // Track last row that was saved to buffer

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

// Helper: save a specific screen row to scrollback buffer
static void fb_save_row_to_buffer(uint8_t screen_row) {
    volatile uint16_t *vram = VGA_ADDR;
    uint32_t buf_line = current_line % SCROLLBACK_LINES;
    
    for (uint32_t col = 0; col < VGA_WIDTH; col++) {
        scrollback_buffer[buf_line * VGA_WIDTH + col] = vram[screen_row * VGA_WIDTH + col];
    }
    current_line++;
}

void fb_scroll_up(uint8_t lines)
{
    if (lines == 0)
        return;
    if (lines > VGA_ROWS)
        lines = VGA_ROWS;

    volatile uint16_t *vram = VGA_ADDR;
    
    // Save clock area (row 0, cols 72-79) before scrolling
    uint16_t clock_area[8];
    for (uint32_t col = 72; col < VGA_COLS; col++) {
        clock_area[col - 72] = vram[col];
    }
    
    // Save each line being scrolled off to scrollback buffer
    for (uint8_t line = 0; line < lines; line++) {
        // Save top line to scrollback before it gets scrolled off
        fb_save_row_to_buffer(0);
        
        // Shift screen content up by one line (all rows 0-24)
        for (uint32_t i = 0; i < (VGA_ROWS - 1) * VGA_COLS; i++) {
            vram[i] = vram[i + VGA_COLS];
        }
        
        // Clear row 24 (the new bottom row)
        uint16_t blank = ((uint16_t)ATTR_DEFAULT << 8) | (uint8_t)' ';
        for (uint32_t i = (VGA_ROWS - 1) * VGA_COLS; i < VGA_ROWS * VGA_COLS; i++) {
            vram[i] = blank;
        }
    }
    
    // Restore clock area (row 0, cols 72-79)
    for (uint32_t col = 72; col < VGA_COLS; col++) {
        vram[col] = clock_area[col - 72];
    }
    
    // Reset view to latest when new content is added
    view_offset = 0;
    last_saved_row = 255; // Reset tracking after scroll
}

// Shared cursor state for all prints
uint8_t fb_cursor_row = 0;
uint8_t fb_cursor_col = 0;

// Helper function to copy current VGA screen to scrollback buffer
static void fb_save_screen_to_scrollback(void) {
    volatile uint16_t *vram = VGA_ADDR;
    
    // Save all 25 lines currently on screen to scrollback buffer
    for (uint32_t row = 0; row < VGA_HEIGHT; row++) {
        uint32_t buf_line = current_line % SCROLLBACK_LINES;
        for (uint32_t col = 0; col < VGA_WIDTH; col++) {
            scrollback_buffer[buf_line * VGA_WIDTH + col] = vram[row * VGA_WIDTH + col];
        }
        current_line++;
    }
}

// Kernel-side print routine
void fb_puts(uint8_t *row, uint8_t *col, const char *str, uint8_t color) {
    
    for (; *str; str++) {
        if (*str == '\n') {
            // Save completed line to buffer before moving to next
            if (*row < VGA_ROWS && *row != last_saved_row) {
                fb_save_row_to_buffer(*row);
                last_saved_row = *row;
            }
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
                    // Save wrapped line
                    if (*row < VGA_ROWS && *row != last_saved_row) {
                        fb_save_row_to_buffer(*row);
                        last_saved_row = *row;
                    }
                    (*row)++;
                }
            }
        } else {
            framebuffer_write(*row, *col, *str, color, 0x0);
            (*col)++;
            if (*col >= VGA_COLS) {
                *col = 0;
                // Save wrapped line
                if (*row < VGA_ROWS && *row != last_saved_row) {
                    fb_save_row_to_buffer(*row);
                    last_saved_row = *row;
                }
                (*row)++;
            }
        }
        
        if (*row >= VGA_ROWS) {
            fb_scroll_up(1);
            *row = VGA_ROWS - 1;
            last_saved_row = 255; // Reset to force save after scroll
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

// Initialize scrollback buffer
void fb_scrollback_init(void) {
    current_line = 0;
    view_offset = 0;
    
    // Clear scrollback buffer
    uint16_t blank = ((uint16_t)ATTR_DEFAULT << 8) | (uint8_t)' ';
    for (uint32_t i = 0; i < SCROLLBACK_LINES * VGA_WIDTH; i++) {
        scrollback_buffer[i] = blank;
    }
    
    // Copy current screen content to scrollback buffer
    fb_save_screen_to_scrollback();
}

// Redraw screen from scrollback buffer
static void fb_scrollback_redraw(void) {
    volatile uint16_t *vram = VGA_ADDR;
    
    // Save clock area (row 0, cols 72-79) before redrawing
    uint16_t clock_area[8];
    for (uint32_t col = 72; col < VGA_COLS; col++) {
        clock_area[col - 72] = vram[col];
    }
    
    // Calculate starting line in history
    // current_line points to next line to write
    // view_offset = 0 means show latest 25 lines (rows 0-24)
    // view_offset = 5 means scroll back 5 lines
    
    int32_t start_line = (int32_t)current_line - VGA_HEIGHT - (int32_t)view_offset;
    if (start_line < 0) start_line = 0;
    
    // Draw all VGA_HEIGHT lines from scrollback (rows 0-24)
    for (uint32_t row = 0; row < VGA_HEIGHT; row++) {
        uint32_t history_line = (start_line + row) % SCROLLBACK_LINES;
        
        for (uint32_t col = 0; col < VGA_WIDTH; col++) {
            uint16_t cell = scrollback_buffer[history_line * VGA_WIDTH + col];
            vram[row * VGA_WIDTH + col] = cell;
        }
    }
    
    // Restore clock area (row 0, cols 72-79)
    for (uint32_t col = 72; col < VGA_COLS; col++) {
        vram[col] = clock_area[col - 72];
    }
    
    // Show indicator if scrolled back
    if (view_offset > 0) {
        const char *indicator = "[SCROLLBACK]";
        uint8_t color = 0x70;  // Black on white
        for (int i = 0; indicator[i] && i < 13; i++) {
            vram[i] = ((uint16_t)color << 8) | (uint8_t)indicator[i];
        }
    }
}

// Scroll view up (see older content)
void fb_scrollback_scroll_up(void) {
    // If we're at live view (offset=0), save current screen to buffer first
    if (view_offset == 0) {
        volatile uint16_t *vram = VGA_ADDR;
        // Save current screen content to scrollback buffer (all rows 0-24)
        for (uint32_t row = 0; row < VGA_HEIGHT; row++) {
            uint32_t buf_line = (current_line - VGA_HEIGHT + row) % SCROLLBACK_LINES;
            for (uint32_t col = 0; col < VGA_WIDTH; col++) {
                scrollback_buffer[buf_line * VGA_WIDTH + col] = vram[row * VGA_WIDTH + col];
            }
        }
    }
    
    // Max scroll back is (current_line - (VGA_HEIGHT-1))
    uint32_t max_offset = current_line > (VGA_HEIGHT - 1) ? current_line - (VGA_HEIGHT - 1) : 0;
    
    if (view_offset < max_offset) {
        view_offset += 1;  // Scroll 1 line at a time
        if (view_offset > max_offset) {
            view_offset = max_offset;
        }
        fb_scrollback_redraw();
    }
}

// Scroll view down (see newer content)
void fb_scrollback_scroll_down(void) {
    if (view_offset > 0) {
        view_offset -= 1;  // Scroll 1 line at a time
        fb_scrollback_redraw();
        
        // If back to live view, restore cursor
        if (view_offset == 0) {
            framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
        }
    }
}

// Handle scrollback keys
void fb_scrollback_handle_key(uint8_t scancode) {
    switch(scancode) {
        case 0x48:  // Arrow Up
            fb_scrollback_scroll_up();
            break;
        case 0x50:  // Arrow Down
            fb_scrollback_scroll_down();
            break;
        case 0x49:  // Page Up (alternative)
            fb_scrollback_scroll_up();
            break;
        case 0x51:  // Page Down (alternative)
            fb_scrollback_scroll_down();
            break;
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

void puts_bg(const char* str, uint32_t len, uint8_t fg_color, uint8_t bg_color) {
    for (uint32_t i = 0; i < len; i++) {
        char c = str[i];
        if (c == '\n') {
            fb_cursor_row++;
            fb_cursor_col = 0;
        } else if (c == '\b') {
            if (fb_cursor_col > 0) {
                fb_cursor_col--;
                framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', fg_color, bg_color);
            }
        } else if (c == '\t') {
            for (int j = 0; j < 4; j++) {
                framebuffer_write(fb_cursor_row, fb_cursor_col, ' ', fg_color, bg_color);
                if (++fb_cursor_col >= VGA_COLS) {
                    fb_cursor_col = 0;
                    fb_cursor_row++;
                }
            }
        } else {
            framebuffer_write(fb_cursor_row, fb_cursor_col, c, fg_color, bg_color);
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
    // Reserve row 24 for clock - treat row 23 as the last usable row
    const uint8_t MAX_USABLE_ROW = VGA_ROWS - 2; // Row 23 (0-indexed)
    
    if (c == '\n') {
        fb_cursor_row++;
        fb_cursor_col = 0;
        
        // Scroll by 2 when we're on row 23, to make room for output + prompt
        if (fb_cursor_row >= MAX_USABLE_ROW) {
            fb_scroll_up(2);
            fb_cursor_row -= 2;
        }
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
    
    // Safety: scroll if somehow we exceeded the max row (shouldn't happen with newline check above)
    if (fb_cursor_row > MAX_USABLE_ROW) {
        fb_scroll_up(fb_cursor_row - MAX_USABLE_ROW);
        fb_cursor_row = MAX_USABLE_ROW;
    }
    
    framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
}
