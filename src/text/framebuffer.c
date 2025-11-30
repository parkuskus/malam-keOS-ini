#include <stdint.h>
#include "header/text/framebuffer.h"
#include "header/graphics/graphics.h"

#define FB_COLS (SCREEN_WIDTH / BLOCK_WIDTH)
#define FB_ROWS (SCREEN_HEIGHT / BLOCK_HEIGHT - 1) // leave last row for cursor playfield

struct Cell {
    char ch;
    uint8_t color;
};

static struct Cell scrollback[SCROLLBACK_LINES][FB_COLS];
static uint32_t sb_line = 0;   // logical line index being written
static uint8_t sb_col = 0;     // column in current logical line
static uint32_t view_offset = 0; // how many lines above the tail we are viewing

// Shared cursor state for all prints (exposed)
uint8_t fb_cursor_row = 0;
uint8_t fb_cursor_col = 0;

static inline uint32_t max_view_offset(void) {
    uint32_t lines_available = (sb_line + 1 < SCROLLBACK_LINES) ? (sb_line + 1) : SCROLLBACK_LINES;
    if (lines_available <= FB_ROWS) return 0;
    return lines_available - FB_ROWS;
}

static void clear_scrollback_row(uint32_t line) {
    uint32_t idx = line % SCROLLBACK_LINES;
    for (uint32_t c = 0; c < FB_COLS; c++) {
        scrollback[idx][c].ch = 0;
        scrollback[idx][c].color = DEFAULT_COLOR_FG;
    }
}

static void clear_scrollback_all(void) {
    for (uint32_t i = 0; i < SCROLLBACK_LINES; i++) {
        for (uint32_t c = 0; c < FB_COLS; c++) {
            scrollback[i][c].ch = 0;
            scrollback[i][c].color = DEFAULT_COLOR_FG;
        }
    }
    sb_line = 0;
    sb_col = 0;
    view_offset = 0;
}

// Redraw visible window from scrollback buffer
static void render_view(void) {
    clear_screen();

    int32_t base = (int32_t)sb_line - (int32_t)view_offset - (int32_t)(FB_ROWS - 1);
    if (base < 0) base = 0;

    for (uint32_t row = 0; row < FB_ROWS; row++) {
        uint32_t line = (uint32_t)base + row;
        if (line > sb_line) continue;
        uint32_t idx = line % SCROLLBACK_LINES;
        for (uint32_t col = 0; col < FB_COLS; col++) {
            char ch = scrollback[idx][col].ch;
            uint8_t color = scrollback[idx][col].color;
            if (ch == 0) ch = ' ';
            graphics_write_char((uint8_t)col, (uint8_t)row, ch, color);
        }
    }

    // Cursor visible only when at tail
    if (view_offset == 0) {
        uint32_t base_line = (uint32_t)base;
        uint32_t cur_row = (sb_line >= base_line) ? (sb_line - base_line) : 0;
        if (cur_row >= FB_ROWS) cur_row = FB_ROWS - 1;
        fb_cursor_row = (uint8_t)cur_row;
        fb_cursor_col = sb_col;
        framebuffer_set_cursor(fb_cursor_row, fb_cursor_col);
        draw_cursor();
    }
    swap_buffer();
}

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    if (r >= FB_ROWS) r = FB_ROWS - 1;
    if (c >= FB_COLS) c = FB_COLS - 1;
    fb_cursor_row = r;
    fb_cursor_col = c;
    graphics_set_cursor(c, r);
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    (void)bg;
    if (row >= FB_ROWS || col >= FB_COLS) return;
    graphics_write_char(col, row, c, fg);
    swap_buffer();
}

void framebuffer_clear(void) {
    clear_scrollback_all();
    clear_scrollback_row(0);
    render_view();
}

static void sb_newline(void) {
    sb_col = 0;
    sb_line++;
    clear_scrollback_row(sb_line);
}

void fb_scroll_up(uint8_t lines) {
    (void)lines;
    // Align view to tail and redraw
    view_offset = 0;
    render_view();
}

// Kernel-side print routine
void fb_puts(uint8_t *row, uint8_t *col, const char *str, uint8_t color) {
    (void)row; (void)col; // we drive position from scrollback pointers
    if (!str) return;

    for (; *str; str++) {
        if (*str == '\n') {
            sb_newline();
        } else if (*str == '\b') {
            if (sb_col > 0) {
                sb_col--;
            } else if (sb_line > 0) {
                sb_line--;
                sb_col = FB_COLS - 1;
            }
            uint32_t idx = sb_line % SCROLLBACK_LINES;
            scrollback[idx][sb_col].ch = ' ';
            scrollback[idx][sb_col].color = color;
        } else if (*str == '\t') {
            for (int i = 0; i < 4; i++) {
                uint32_t idx = sb_line % SCROLLBACK_LINES;
                scrollback[idx][sb_col].ch = ' ';
                scrollback[idx][sb_col].color = color;
                sb_col++;
                if (sb_col >= FB_COLS) {
                    sb_newline();
                }
            }
        } else {
            uint32_t idx = sb_line % SCROLLBACK_LINES;
            scrollback[idx][sb_col].ch = *str;
            scrollback[idx][sb_col].color = color;
            sb_col++;
            if (sb_col >= FB_COLS) {
                sb_newline();
            }
        }
    }

    // Snap view to tail on new output
    view_offset = 0;
    render_view();
}

void fb_put_hex(uint8_t *row, uint8_t *col, uint32_t val, uint8_t attr) {
    (void)row; (void)col;
    static const char *hex = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        char c = hex[(val >> (i * 4)) & 0xF];
        fb_puts(0, 0, (char[]){c, 0}, attr);
    }
}

// Scrollback handlers
void fb_scrollback_init(void) {
    framebuffer_clear();
}

void fb_scrollback_scroll_up(void) {
    uint32_t max_off = max_view_offset();
    uint32_t step = (FB_ROWS > 1) ? (FB_ROWS / 2) : 1;
    if (step == 0) step = 1;
    if (view_offset + step > max_off) view_offset = max_off;
    else view_offset += step;
    render_view();
}

void fb_scrollback_scroll_down(void) {
    uint32_t step = (FB_ROWS > 1) ? (FB_ROWS / 2) : 1;
    if (step == 0) step = 1;
    if (view_offset >= step) view_offset -= step;
    else view_offset = 0;
    render_view();
}

void fb_scrollback_handle_key(uint8_t scancode) {
    // PageUp/PageDown or Ctrl+Arrow Up/Down
    if (scancode == 0x49 || scancode == 0x48) {
        fb_scrollback_scroll_up();
    } else if (scancode == 0x51 || scancode == 0x50) {
        fb_scrollback_scroll_down();
    }
}

/* ======= Kernel-user helpers ======= */
void puts(const char *str, uint32_t len, uint8_t color) {
    (void)len;
    fb_puts(&fb_cursor_row, &fb_cursor_col, str, color);
}

void putchar(char c, uint8_t color) {
    char buf[2] = {c, 0};
    fb_puts(&fb_cursor_row, &fb_cursor_col, buf, color);
}
