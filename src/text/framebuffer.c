#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"
#include "header/graphics/graphics.h"


static inline uint8_t vga_to_graphics_color(uint8_t vga)
{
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

void framebuffer_disable_graphics_mode(void) {
    graphics_mode_active = false;
}

// VGA Mode 3 (80x25 text) register values
static const uint8_t vga_mode3_misc = 0x67;
static const uint8_t vga_mode3_seq[5] = { 0x03, 0x00, 0x03, 0x00, 0x02 };
static const uint8_t vga_mode3_crtc[25] = {
    0x5F, 0x4F, 0x50, 0x82, 0x55, 0x81, 0xBF, 0x1F,
    0x00, 0x4F, 0x0D, 0x0E, 0x00, 0x00, 0x00, 0x50,
    0x9C, 0x0E, 0x8F, 0x28, 0x1F, 0x96, 0xB9, 0xA3, 0xFF
};
static const uint8_t vga_mode3_gc[9] = {
    0x00, 0x00, 0x00, 0x00, 0x00, 0x10, 0x0E, 0x00, 0xFF
};
static const uint8_t vga_mode3_ac[21] = {
    0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x14, 0x07,
    0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    0x0C, 0x00, 0x0F, 0x08, 0x00
};

// Switch to VGA text mode (80x25, mode 0x03)
void switch_to_text_mode(void) {
    uint8_t i;
    
    // Disable graphics mode flag
    graphics_mode_active = false;
    
    // Write Miscellaneous Output Register
    out(0x3C2, vga_mode3_misc);
    
    // Write Sequencer registers
    // First, do synchronous reset
    out(0x3C4, 0x00);
    out(0x3C5, 0x01);  // Synchronous reset
    
    for (i = 1; i < 5; i++) {
        out(0x3C4, i);
        out(0x3C5, vga_mode3_seq[i]);
    }
    
    // End reset
    out(0x3C4, 0x00);
    out(0x3C5, 0x03);
    
    // Unlock CRTC registers (clear protect bit)
    out(0x3D4, 0x11);
    out(0x3D5, in(0x3D5) & 0x7F);
    
    // Write CRTC registers
    for (i = 0; i < 25; i++) {
        out(0x3D4, i);
        out(0x3D5, vga_mode3_crtc[i]);
    }
    
    // Write Graphics Controller registers
    for (i = 0; i < 9; i++) {
        out(0x3CE, i);
        out(0x3CF, vga_mode3_gc[i]);
    }
    
    // Write Attribute Controller registers
    in(0x3DA);  // Reset flip-flop
    for (i = 0; i < 21; i++) {
        out(0x3C0, i);
        out(0x3C0, vga_mode3_ac[i]);
    }
    
    // Lock 16-color palette and enable display
    in(0x3DA);
    out(0x3C0, 0x20);
    
    // Set up standard VGA 16-color palette
    out(0x3C8, 0);  // Start at color 0
    // Standard CGA/EGA colors
    static const uint8_t palette16[48] = {
        0x00, 0x00, 0x00,  // 0: Black
        0x00, 0x00, 0x2A,  // 1: Blue
        0x00, 0x2A, 0x00,  // 2: Green
        0x00, 0x2A, 0x2A,  // 3: Cyan
        0x2A, 0x00, 0x00,  // 4: Red
        0x2A, 0x00, 0x2A,  // 5: Magenta
        0x2A, 0x15, 0x00,  // 6: Brown
        0x2A, 0x2A, 0x2A,  // 7: Light Gray
        0x15, 0x15, 0x15,  // 8: Dark Gray
        0x15, 0x15, 0x3F,  // 9: Light Blue
        0x15, 0x3F, 0x15,  // 10: Light Green
        0x15, 0x3F, 0x3F,  // 11: Light Cyan
        0x3F, 0x15, 0x15,  // 12: Light Red
        0x3F, 0x15, 0x3F,  // 13: Light Magenta
        0x3F, 0x3F, 0x15,  // 14: Yellow
        0x3F, 0x3F, 0x3F   // 15: White
    };
    for (i = 0; i < 48; i++) {
        out(0x3C9, palette16[i]);
    }
    
    // Load 8x16 VGA font into Plane 2
    // This is CRITICAL - without font data, text mode shows garbage
    
    // Set up to write to Plane 2 (font memory)
    out(0x3C4, 0x02);  // Map Mask register
    out(0x3C5, 0x04);  // Write to Plane 2 only
    
    out(0x3C4, 0x04);  // Memory Mode register  
    out(0x3C5, 0x06);  // Sequential access, extended memory
    
    out(0x3CE, 0x05);  // Graphics Mode register
    out(0x3CF, 0x00);  // Write mode 0, read mode 0
    
    out(0x3CE, 0x06);  // Miscellaneous register
    out(0x3CF, 0x0C);  // Map at A0000, sequential
    
    // Copy basic 8x16 font for printable ASCII (32-126)
    // Each character is 16 bytes (16 rows of 8 pixels)
    volatile uint8_t *font_mem = (volatile uint8_t *)0xC00A0000;
    
    // Simple block font: just make character visible with solid pattern
    // Character 0xDB (219) = full block - used for Bad Apple
    for (int ch = 0; ch < 256; ch++) {
        uint8_t *glyph = (uint8_t *)(font_mem + ch * 32);  // 32 bytes per char slot
        
        if (ch == 0xDB) {
            // Full block - all pixels on
            for (int row = 0; row < 16; row++) {
                glyph[row] = 0xFF;
            }
        } else if (ch == ' ' || ch == 0) {
            // Space/null - all pixels off
            for (int row = 0; row < 16; row++) {
                glyph[row] = 0x00;
            }
        } else if (ch >= 'A' && ch <= 'Z') {
            // Simple visible pattern for letters
            for (int row = 0; row < 16; row++) {
                glyph[row] = 0x7E;  // Vertical bars
            }
        } else if (ch >= 'a' && ch <= 'z') {
            for (int row = 0; row < 16; row++) {
                glyph[row] = 0x3C;
            }
        } else if (ch >= '0' && ch <= '9') {
            for (int row = 0; row < 16; row++) {
                glyph[row] = 0x18;  // Center line
            }
        } else {
            // Other chars - simple pattern
            for (int row = 0; row < 16; row++) {
                glyph[row] = (row % 2) ? 0xAA : 0x55;  // Checkerboard
            }
        }
    }
    
    // Restore normal text mode memory access
    out(0x3C4, 0x02);  // Map Mask register
    out(0x3C5, 0x03);  // Write to Planes 0 and 1
    
    out(0x3C4, 0x04);  // Memory Mode register
    out(0x3C5, 0x02);  // Odd/even mode
    
    out(0x3CE, 0x05);  // Graphics Mode register
    out(0x3CF, 0x10);  // Odd/even mode
    
    out(0x3CE, 0x06);  // Miscellaneous register
    out(0x3CF, 0x0E);  // Map at B8000, odd/even
    
    // Wait for VGA to stabilize - read Input Status Register multiple times
    // This is similar to what happens when keyboard is pressed
    for (int wait = 0; wait < 100; wait++) {
        in(0x3DA);  // Read Input Status 1
        for (volatile int d = 0; d < 10000; d++);  // Small delay
    }
    
    // Wait for vertical retrace
    while (in(0x3DA) & 0x08);  // Wait for retrace to end
    while (!(in(0x3DA) & 0x08));  // Wait for retrace to start
    
    // Clear text mode screen directly
    volatile uint8_t *vga = (volatile uint8_t *)0xC00B8000;
    for (uint16_t j = 0; j < 80 * 25; j++) {
        vga[j * 2] = ' ';
        vga[j * 2 + 1] = 0x0F;  // White on black
    }
    
    // Another retrace wait for stability
    while (in(0x3DA) & 0x08);
    while (!(in(0x3DA) & 0x08));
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
    const uint8_t MAX_USABLE_ROW = VGA_ROWS - 1; // Row 24
    
    // In graphics mode, erase cursor before writing
    if (graphics_mode_active) {
        erase_cursor();
    }
    
    for (uint32_t i = 0; i < len; i++) {
        char c = str[i];
        if (c == '\n') {
            fb_cursor_row++;
            fb_cursor_col = 0;
            
            // Scroll if we've moved past row 24
            if (fb_cursor_row >= VGA_ROWS) {
                fb_scroll_up(1);
                fb_cursor_row = MAX_USABLE_ROW;
            }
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
                    
                    // Scroll if we've wrapped to a new row and it's past row 24
                    if (fb_cursor_row >= VGA_ROWS) {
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
                
                // Scroll if we've wrapped to a new row and it's past row 24
                if (fb_cursor_row >= VGA_ROWS) {
                    fb_scroll_up(1);
                    fb_cursor_row = MAX_USABLE_ROW;
                }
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

void puts_bg(const char* str, uint32_t len, uint8_t fg_color, uint8_t bg_color) {
    const uint8_t MAX_USABLE_ROW = VGA_ROWS - 1; // Row 24
    
    // In graphics mode, erase cursor before writing
    if (graphics_mode_active) {
        erase_cursor();
    }
    
    for (uint32_t i = 0; i < len; i++) {
        char c = str[i];
        if (c == '\n') {
            fb_cursor_row++;
            fb_cursor_col = 0;
            
            // Scroll if we've moved past row 24
            if (fb_cursor_row >= VGA_ROWS) {
                fb_scroll_up(1);
                fb_cursor_row = MAX_USABLE_ROW;
            }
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
                    
                    // Scroll if we've wrapped to a new row and it's past row 24
                    if (fb_cursor_row >= VGA_ROWS) {
                        fb_scroll_up(1);
                        fb_cursor_row = MAX_USABLE_ROW;
                    }
                }
            }
        } else {
            framebuffer_write(fb_cursor_row, fb_cursor_col, c, fg_color, bg_color);
            fb_cursor_col++;
            if (fb_cursor_col >= VGA_COLS) {
                fb_cursor_col = 0;
                fb_cursor_row++;
                
                // Scroll if we've wrapped to a new row and it's past row 24
                if (fb_cursor_row >= VGA_ROWS) {
                    fb_scroll_up(1);
                    fb_cursor_row = MAX_USABLE_ROW;
                }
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
