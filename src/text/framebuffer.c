#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"
#include "header/graphics/graphics.h"

// Map simple 4-bit VGA color values (0-15) to graphics palette indices.
// For now use identity mapping for 0-15; this can be tuned to a nicer palette later.
static inline uint8_t vga_to_graphics_color(uint8_t vga)
{
    // Map 4-bit VGA colors (0-15) to palette indices chosen to preserve
    // the general hue while making bright variants pop. This table is
    // deliberately easy to tweak if you want different palette indices.
    // Brighter palette mapping to make colors pop in graphics mode.
    static const uint8_t map[16] = {
        /* 0  black   */ 0,
        /* 1  blue    */ 21,
        /* 2  green   */ 46,
        /* 3  cyan    */ 75,
        /* 4  red     */ 201,
        /* 5  magenta */ 214,
        /* 6  brown   */ 244, // map brown -> yellowish bright
        /* 7  light   */ 250,
        /* 8  dark    */ 200,
        /* 9  bright blue  */ 24,
        /*10  bright green */ 82,
        /*11  bright cyan  */ 100,
        /*12  bright red   */ 230,
        /*13  bright mag   */ 238,
        /*14  yellowish    */ 244,
        /*15  white/bright */ 255
    };

    return map[vga & 0x0F];
}

#define VGA_ADDR ((volatile uint16_t *)0xC00B8000)
#define VGA_COLS 80
#define VGA_ROWS 25

// attr default kalau mau ngebersihin baris (putih di atas hitam)
#define ATTR_DEFAULT 0x0F

// Graphics mode flag
static bool graphics_mode_active = false;

// Cursor blink state for graphics mode
static bool cursor_visible = true;
static uint32_t blink_counter = 0;
#define BLINK_RATE 500  // Toggle every 500ms (at 1000Hz timer)

// Scrollback buffer: stores SCROLLBACK_LINES * VGA_WIDTH cells (char + attr)
static uint16_t scrollback_buffer[SCROLLBACK_LINES * VGA_WIDTH];
static uint32_t current_line = 0;  // Current line being written in circular buffer
static uint32_t view_offset = 0;   // How many lines scrolled back (0 = latest)
static uint8_t last_saved_row = 0; // Track last row that was saved to buffer
static uint32_t lines_on_screen = 24; // Track how many lines are currently visible
static bool screen_saved = false;  // Track if we've saved screen for current scrollback session

void framebuffer_enable_graphics_mode(void) {
    graphics_mode_active = true;
}

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    if (graphics_mode_active) {
        graphics_set_cursor(c, r);
        return;
    }
    
    uint16_t pos = r * 80 + c;
    out(CURSOR_PORT_CMD, 0x0E);
    out(CURSOR_PORT_DATA, (uint8_t)(pos >> 8));
    out(CURSOR_PORT_CMD, 0x0F);
    out(CURSOR_PORT_DATA, (uint8_t)(pos & 0xFF));
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    if (graphics_mode_active) {
        // Draw background block first, then draw character in foreground color.
        uint8_t fg_idx = vga_to_graphics_color(fg & 0x0F);
        uint8_t bg_idx = vga_to_graphics_color(bg & 0x0F);

        graphics_set_block(col, row, bg_idx);
        graphics_write_char(col, row, c, fg_idx);
        return;
    }
    
    uint16_t index = row * 80 + col;
    uint8_t attribute = (bg << 4) | (fg & 0x0F);
    FRAMEBUFFER_MEMORY_OFFSET[index * 2]     = (uint8_t) c;
    FRAMEBUFFER_MEMORY_OFFSET[index * 2 + 1] = attribute;
}

void framebuffer_clear(void) {
    if (graphics_mode_active) {
        clear_screen();
        swap_buffer();
        return;
    }
    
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
    
    if (graphics_mode_active) {
        // Graphics mode scrolling: use graphics_scroll for each line
        for (uint8_t i = 0; i < lines; i++) {
            graphics_scroll();
        }
        return;
    }
    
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
        // Save row 1 (first text line below clock) to scrollback before it gets scrolled to row 0
        // Don't save row 0 itself since it contains the clock
        fb_save_row_to_buffer(1);
        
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
    screen_saved = false;  // Reset for next scrollback session
    last_saved_row = 255; // Reset tracking after scroll
}

// Shared cursor state for all prints
uint8_t fb_cursor_row = 0;
uint8_t fb_cursor_col = 0;

// Kernel-side print routine
void fb_puts(uint8_t *row, uint8_t *col, const char *str, uint8_t color) {
    // If user is typing and we're in scrollback mode, return to live view
    if (view_offset > 0) {
        // Discard the saved screen state (23 lines)
        if (current_line >= 23) {
            current_line -= 23;
        }
        view_offset = 0;
        screen_saved = false;  // Reset for next scrollback session
        
        // Clear scrollback indicator
        volatile uint16_t *vram = VGA_ADDR;
        for (int i = 0; i < 13 && i < 72; i++) {
            vram[i] = ((uint16_t)0x00 << 8) | (uint8_t)' ';
        }
        
        // Cursor will be updated at end of this function
    }
    
    for (; *str; str++) {
        if (*str == '\n') {
            // Save completed line to buffer before moving to next
            // Don't save row 0 (clock row)
            if (*row > 0 && *row < VGA_ROWS && *row != last_saved_row) {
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
                    // Save wrapped line (but not row 0)
                    if (*row > 0 && *row < VGA_ROWS && *row != last_saved_row) {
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
                // Save wrapped line (but not row 0)
                if (*row > 0 && *row < VGA_ROWS && *row != last_saved_row) {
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
    
    // Don't save initial screen - let it naturally save as content scrolls
}

// Redraw screen from scrollback buffer
static void fb_scrollback_redraw(void) {
    volatile uint16_t *vram = VGA_ADDR;
    
    // Save clock area (row 0, cols 72-79) before redrawing
    uint16_t clock_area[8];
    for (uint32_t col = 72; col < VGA_COLS; col++) {
        clock_area[col - 72] = vram[col];
    }
    
    // Calculate which historical lines to show
    // When view_offset = 1: show the saved screen (lines current_line-24 to current_line-1)
    // When view_offset = 2: show one line earlier, etc.
    // The last line we show is at (current_line - view_offset)
    // We want to show 24 lines ending at that position
    
    int32_t last_line_to_show = (int32_t)current_line - (int32_t)view_offset;
    int32_t first_line_to_show = last_line_to_show - 23;  // Show 24 lines total: from first to last (inclusive)
    
    if (first_line_to_show < 0) first_line_to_show = 0;
    
    // Clear row 0 (except clock area which we restore later)
    for (uint32_t col = 0; col < 72; col++) {
        vram[col] = ((uint16_t)0x00 << 8) | (uint8_t)' ';
    }
    
    // Draw 24 lines from scrollback into rows 1-24
    for (uint32_t row = 1; row < VGA_HEIGHT; row++) {
        int32_t line_idx = first_line_to_show + (row - 1);
        
        if (line_idx >= 0 && line_idx < (int32_t)current_line) {
            uint32_t buf_idx = line_idx % SCROLLBACK_LINES;
            
            for (uint32_t col = 0; col < VGA_WIDTH; col++) {
                uint16_t cell = scrollback_buffer[buf_idx * VGA_WIDTH + col];
                vram[row * VGA_WIDTH + col] = cell;
            }
        } else {
            // No history for this line, clear it
            for (uint32_t col = 0; col < VGA_WIDTH; col++) {
                vram[row * VGA_WIDTH + col] = ((uint16_t)0x00 << 8) | (uint8_t)' ';
            }
        }
    }
    
    // Restore clock area (row 0, cols 72-79)
    for (uint32_t col = 72; col < VGA_COLS; col++) {
        vram[col] = clock_area[col - 72];
    }
    
    // Show indicator if scrolled back (in row 0, left side - not overlapping clock)
    if (view_offset > 0) {
        const char *indicator = "[SCROLLBACK]";
        uint8_t color = 0x70;  // Black on white
        for (int i = 0; indicator[i] && i < 13 && i < 72; i++) {  // Don't overlap clock at col 72
            vram[i] = ((uint16_t)color << 8) | (uint8_t)indicator[i];
        }
    } else {
        // Clear the indicator area when back to live view
        for (int i = 0; i < 13; i++) {
            // Don't clear if it would overlap with clock area
            if (i < 72) {
                vram[i] = ((uint16_t)0x00 << 8) | (uint8_t)' ';
            }
        }
    }
}

// Scroll view up (see older content)
void fb_scrollback_scroll_up(void) {
    // First time entering scrollback: save current screen state
    if (view_offset == 0 && !screen_saved) {
        volatile uint16_t *vram = VGA_ADDR;
        // Save what's currently on screen (rows 1-23, row 24 is reserved)
        for (uint32_t row = 1; row < VGA_HEIGHT - 1; row++) {  // VGA_HEIGHT - 1 = 24, so row < 24 means rows 1-23
            uint32_t buf_line = current_line % SCROLLBACK_LINES;
            for (uint32_t col = 0; col < VGA_WIDTH; col++) {
                scrollback_buffer[buf_line * VGA_WIDTH + col] = vram[row * VGA_WIDTH + col];
            }
            current_line++;
        }
        lines_on_screen = 23;
        screen_saved = true;
    }
    
    // Now we can scroll back
    // Total content available = lines scrolled off (buffer) + lines on screen (23)
    uint32_t total_lines = current_line;
    
    // Can scroll back up to (total_lines - 23) times
    uint32_t max_offset = total_lines > 23 ? total_lines - 23 : 0;
    
    if (view_offset < max_offset) {
        view_offset++;
        fb_scrollback_redraw();
    }
}

// Scroll view down (see newer content)
void fb_scrollback_scroll_down(void) {
    if (view_offset > 0) {
        view_offset -= 1;  // Scroll 1 line at a time
        fb_scrollback_redraw();  // Always redraw to show the correct frame
        
        if (view_offset == 0) {
            // Back to live view - discard the saved screen state
            // Roll back current_line by 23 to remove saved screen (rows 1-23)
            if (current_line >= 23) {
                current_line -= 23;
            }
            screen_saved = false;  // Reset flag for next scrollback session
            
            // Clear scrollback indicator in row 0
            volatile uint16_t *vram = VGA_ADDR;
            for (int i = 0; i < 13 && i < 72; i++) {
                vram[i] = ((uint16_t)0x00 << 8) | (uint8_t)' ';
            }
            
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

// Check if currently in scrollback mode
bool fb_is_in_scrollback(void) {
    return view_offset > 0;
}

void puts(const char* str, uint32_t len, uint8_t color) {
    const uint8_t MAX_USABLE_ROW = VGA_ROWS - 2; // Row 23
    
    // In graphics mode, erase cursor before writing
    if (graphics_mode_active) {
        erase_cursor();
    }
    
    for (uint32_t i = 0; i < len; i++) {
        // Check if we're at row 24 before processing character
        if (fb_cursor_row >= VGA_ROWS - 1) {
            fb_scroll_up(fb_cursor_row - MAX_USABLE_ROW);
            fb_cursor_row = MAX_USABLE_ROW;
        }
        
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
    
    // In graphics mode, draw cursor and swap buffer once at the end
    if (graphics_mode_active) {
        cursor_visible = true;  // Reset blink state when typing
        blink_counter = 0;
        draw_cursor();
        swap_buffer();
    }
}

void puts_bg(const char* str, uint32_t len, uint8_t fg_color, uint8_t bg_color) {
    const uint8_t MAX_USABLE_ROW = VGA_ROWS - 2; // Row 23
    
    // In graphics mode, erase cursor before writing
    if (graphics_mode_active) {
        erase_cursor();
    }
    
    for (uint32_t i = 0; i < len; i++) {
        // Check if we're at row 24 before processing character
        if (fb_cursor_row >= VGA_ROWS - 1) {
            fb_scroll_up(fb_cursor_row - MAX_USABLE_ROW);
            fb_cursor_row = MAX_USABLE_ROW;
        }
        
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
    
    // In graphics mode, draw cursor and swap buffer once at the end
    if (graphics_mode_active) {
        cursor_visible = true;  // Reset blink state when typing
        blink_counter = 0;
        draw_cursor();
        swap_buffer();
    }
}

void putchar(char c, uint8_t color) {
    // Reserve row 24, so shell only uses rows 1-23
    const uint8_t MAX_USABLE_ROW = VGA_ROWS - 2; // Row 23 (0-indexed)
    
    // In graphics mode, erase cursor before writing
    if (graphics_mode_active) {
        erase_cursor();
    }
    
    // Check if we're at or beyond row 24 - scroll BEFORE doing anything
    if (fb_cursor_row >= VGA_ROWS - 1) {  // Row 24 or beyond
        fb_scroll_up(fb_cursor_row - MAX_USABLE_ROW);
        fb_cursor_row = MAX_USABLE_ROW;
    }
    
    if (c == '\n') {
        fb_cursor_row++;
        fb_cursor_col = 0;
        
        // Check again after newline
        if (fb_cursor_row > MAX_USABLE_ROW) {
            fb_scroll_up(1);
            fb_cursor_row = MAX_USABLE_ROW;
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
                // Check if wrapping moved us beyond max row
                if (fb_cursor_row > MAX_USABLE_ROW) {
                    fb_scroll_up(1);
                    fb_cursor_row = MAX_USABLE_ROW;
                }
            }
        }
    } else {
        framebuffer_write(fb_cursor_row, fb_cursor_col, c, color, 0x0);
        fb_cursor_col++;
        if (fb_cursor_col >= VGA_COLS) {
            fb_cursor_col = 0;
            fb_cursor_row++;
            // Check if wrapping moved us beyond max row
            if (fb_cursor_row > MAX_USABLE_ROW) {
                fb_scroll_up(1);
                fb_cursor_row = MAX_USABLE_ROW;
            }
        }
    }
    
    framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
    
    // In graphics mode, draw cursor and swap buffer once at the end
    if (graphics_mode_active) {
        cursor_visible = true;  // Reset blink state when typing
        blink_counter = 0;
        draw_cursor();
        swap_buffer();
    }
}

/**
 * Timer tick handler for cursor blinking (called by timer interrupt)
 * This makes the cursor blink at ~2Hz (toggle every 500ms)
 */
void framebuffer_timer_tick(void) {
    if (!graphics_mode_active) {
        return;  // Only blink in graphics mode
    }
    
    blink_counter++;
    if (blink_counter >= BLINK_RATE) {
        blink_counter = 0;
        cursor_visible = !cursor_visible;
        
        // Toggle cursor visibility
        if (cursor_visible) {
            draw_cursor();
        } else {
            erase_cursor();
        }
        swap_buffer();
    }
}
