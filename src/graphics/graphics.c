#include "header/graphics/graphics.h"
#include "header/cpu/portio.h"
#include "header/graphics/font.h"
#include "header/graphics/wallpaper.h"
#include "header/stdlib/string.h"

// Helper: write index+data to VGA registers
static inline void out2(uint16_t port, uint16_t pair) {
    uint8_t idx = (uint8_t)(pair & 0xFF);
    uint8_t val = (uint8_t)(pair >> 8);
    out(port, idx);
    if (port == ATTR_ADDR_REG) {
        // Attribute controller uses the same port for index & data
        out(port, val);
    } else {
        out(port + 1, val);
    }
}

void initialize_vga()
{
    out(MISC_OUT_REG, 0x63);
    out2(CRT_ADDR_REG, (uint16_t)((0x0e << 8) + 0x11));

    out2(CRT_ADDR_REG, (uint16_t)((0x5f << 8) + 0x0));
    out2(CRT_ADDR_REG, (uint16_t)((0x4f << 8) + 0x1));
    out2(CRT_ADDR_REG, (uint16_t)((0x50 << 8) + 0x2));
    out2(CRT_ADDR_REG, (uint16_t)((0x82 << 8) + 0x3));
    out2(CRT_ADDR_REG, (uint16_t)((0x54 << 8) + 0x4));
    out2(CRT_ADDR_REG, (uint16_t)((0x80 << 8) + 0x5));
    out2(CRT_ADDR_REG, (uint16_t)((0xbf << 8) + 0x6));
    out2(CRT_ADDR_REG, (uint16_t)((0x1f << 8) + 0x7));
    out2(CRT_ADDR_REG, (uint16_t)((0x00 << 8) + 0x8));
    out2(CRT_ADDR_REG, (uint16_t)((0x41 << 8) + 0x9));
    out2(CRT_ADDR_REG, (uint16_t)((0x9c << 8) + 0x10));
    out2(CRT_ADDR_REG, (uint16_t)((0x8e << 8) + 0x11));
    out2(CRT_ADDR_REG, (uint16_t)((0x8f << 8) + 0x12));
    out2(CRT_ADDR_REG, (uint16_t)((0x28 << 8) + 0x13));
    out2(CRT_ADDR_REG, (uint16_t)((0x40 << 8) + 0x14));
    out2(CRT_ADDR_REG, (uint16_t)((0x96 << 8) + 0x15));
    out2(CRT_ADDR_REG, (uint16_t)((0xb9 << 8) + 0x16));
    out2(CRT_ADDR_REG, (uint16_t)((0xa3 << 8) + 0x17));

    out2(MEM_MODE_REG, (uint16_t)((0x01 << 8) + 0x01));
    out2(MEM_MODE_REG, (uint16_t)((0x0f << 8) + 0x02));
    out2(MEM_MODE_REG, (uint16_t)((0x00 << 8) + 0x03));
    out2(MEM_MODE_REG, (uint16_t)((0x0e << 8) + 0x04));

    out2(GRAP_ADDR_REG, (uint16_t)((0x40 << 8) + 0x05));
    out2(GRAP_ADDR_REG, (uint16_t)((0x05 << 8) + 0x06));

    in(INPUT_STATUS_1);
    out(ATTR_ADDR_REG, 0x10);
    out2(ATTR_ADDR_REG, 0x41);

    in(INPUT_STATUS_1);
    out(ATTR_ADDR_REG, 0x11);
    out2(ATTR_ADDR_REG, 0x00);

    in(INPUT_STATUS_1);
    out(ATTR_ADDR_REG, 0x12);
    out2(ATTR_ADDR_REG, 0x0f);

    in(INPUT_STATUS_1);
    out(ATTR_ADDR_REG, 0x13);
    out2(ATTR_ADDR_REG, 0x00);

    in(INPUT_STATUS_1);
    out(ATTR_ADDR_REG, 0x14);
    out2(ATTR_ADDR_REG, 0x00);

    uint8_t paletteArray[768] = {
        0, 0, 0, 0, 0, 42, 0, 42, 0, 0, 42, 42,
        42, 0, 0, 42, 0, 42, 42, 21, 0, 42, 42, 42,
        21, 21, 21, 21, 21, 63, 21, 63, 21, 21, 63, 63,
        63, 21, 21, 63, 21, 63, 63, 63, 21, 63, 63, 63,
        0, 0, 0, 5, 5, 5, 8, 8, 8, 11, 11, 11,
        14, 14, 14, 17, 17, 17, 20, 20, 20, 24, 24, 24,
        28, 28, 28, 32, 32, 32, 36, 36, 36, 40, 40, 40,
        45, 45, 45, 50, 50, 50, 56, 56, 56, 63, 63, 63,
        0, 0, 63, 16, 0, 63, 31, 0, 63, 47, 0, 63,
        63, 0, 63, 63, 0, 47, 63, 0, 31, 63, 0, 16,
        63, 0, 0, 63, 16, 0, 63, 31, 0, 63, 47, 0,
        63, 63, 0, 47, 63, 0, 31, 63, 0, 16, 63, 0,
        0, 63, 0, 0, 63, 16, 0, 63, 31, 0, 63, 47,
        0, 63, 63, 0, 47, 63, 0, 31, 63, 0, 16, 63,
        31, 31, 63, 39, 31, 63, 47, 31, 63, 55, 31, 63,
        63, 31, 63, 63, 31, 55, 63, 31, 47, 63, 31, 39,
        63, 31, 31, 63, 39, 31, 63, 47, 31, 63, 55, 31,
        63, 63, 31, 55, 63, 31, 47, 63, 31, 39, 63, 31,
        31, 63, 31, 31, 63, 39, 31, 63, 47, 31, 63, 55,
        31, 63, 63, 31, 55, 63, 31, 47, 63, 31, 39, 63,
        45, 45, 63, 49, 45, 63, 54, 45, 63, 58, 45, 63,
        63, 45, 63, 63, 45, 58, 63, 45, 54, 63, 45, 49,
        63, 45, 45, 63, 49, 45, 63, 54, 45, 63, 58, 45,
        63, 63, 45, 58, 63, 45, 54, 63, 45, 49, 63, 45,
        45, 63, 45, 45, 63, 49, 45, 63, 54, 45, 63, 58,
        45, 63, 63, 45, 58, 63, 23, 29, 27, 44, 31, 33,
        14, 17, 23, 33, 26, 23, 2, 29, 32, 44, 25, 34,
        51, 46, 51, 33, 45, 43, 42, 59, 57, 34, 4, 23,
        2, 21, 21, 48, 30, 40, 51, 37, 40, 49, 7, 29,
        40, 28, 40, 42, 39, 46, 47, 62, 61, 8, 2, 0,
        18, 12, 10, 32, 21, 22, 26, 16, 16, 48, 28, 38,
        45, 40, 37, 12, 1, 8, 30, 23, 32, 14, 39, 41,
        6, 28, 29, 23, 36, 35, 60, 48, 58, 35, 4, 20,
        49, 7, 29, 35, 44, 44, 39, 28, 37, 47, 37, 44,
        56, 31, 44, 39, 33, 30, 47, 44, 43, 37, 18, 31,
        51, 17, 35, 62, 45, 49, 58, 37, 48, 16, 45, 48,
        2, 21, 22, 62, 58, 56, 8, 34, 34, 37, 24, 30,
        60, 52, 49, 37, 56, 54, 12, 28, 28, 21, 29, 30,
        6, 13, 15, 22, 48, 47, 16, 36, 35, 20, 42, 41,
        9, 21, 22, 46, 56, 56, 37, 12, 28, 33, 50, 49,
        28, 45, 43, 41, 49, 52, 55, 61, 61, 2, 5, 6,
        41, 6, 26, 21, 24, 23, 29, 29, 28, 21, 7, 17,
        57, 10, 36, 45, 13, 32, 29, 7, 21, 31, 39, 38,
        41, 44, 43, 37, 37, 37, 9, 7, 10, 17, 17, 18,
        25, 17, 26, 33, 30, 34, 46, 34, 36, 54, 45, 44,
        51, 50, 51, 55, 56, 55, 62, 62, 62, 10, 13, 5,
        28, 20, 11, 30, 27, 14, 17, 19, 11, 26, 17, 19,
        25, 23, 22, 22, 15, 21, 29, 24, 24, 24, 21, 29,
        31, 26, 33, 3, 5, 14, 13, 17, 25, 12, 7, 20,
        18, 8, 16, 7, 5, 15, 10, 13, 19, 24, 9, 20,
        29, 11, 23, 20, 10, 20, 6, 1, 7, 14, 14, 21,
        14, 7, 12, 0, 7, 10, 20, 24, 29, 11, 23, 28,
        16, 22, 28, 22, 17, 17, 14, 27, 28, 12, 7, 7,
        25, 26, 30, 9, 21, 24, 30, 15, 22, 6, 16, 20,
        5, 12, 15, 18, 30, 31, 4, 9, 11, 10, 17, 21,
        22, 30, 31, 9, 15, 15, 18, 13, 14, 13, 21, 24,
        26, 31, 32, 17, 22, 24, 16, 3, 10, 9, 11, 15,
        27, 19, 23, 29, 20, 29, 11, 7, 16, 17, 18, 22,
        25, 15, 28, 21, 12, 25, 21, 16, 25, 16, 9, 20,
        4, 1, 3, 1, 3, 10, 7, 9, 19, 21, 23, 25,
        18, 16, 18, 3, 5, 18, 11, 3, 7, 18, 7, 12,
        26, 13, 19, 22, 11, 16, 29, 27, 28, 25, 25, 26,
        6, 5, 10, 13, 11, 13, 21, 20, 21, 32, 30, 32,
        8, 9, 11, 4, 5, 6, 14, 15, 17, 0, 1, 3};

    out(DAC_WRITE_REG, 0);
    for (int i = 0; i < 768; i += 3)
    {
        out(DAC_DATA_REG, (uint8_t)paletteArray[i]);
        out(DAC_DATA_REG, (uint8_t)paletteArray[i + 1]);
        out(DAC_DATA_REG, (uint8_t)paletteArray[i + 2]);
    }

    out(ATTR_ADDR_REG, 0x20);
    return;
}

uint8_t colLimit = SCREEN_WIDTH/BLOCK_WIDTH;
uint8_t rowLimit = SCREEN_HEIGHT/BLOCK_HEIGHT;
uint8_t rowDisplayLimit = SCREEN_HEIGHT/BLOCK_HEIGHT - 1;

char screenChar[SCREEN_HEIGHT/BLOCK_HEIGHT][SCREEN_WIDTH/BLOCK_WIDTH];
char screenColor[SCREEN_HEIGHT/BLOCK_HEIGHT][SCREEN_WIDTH/BLOCK_WIDTH];

uint8_t backBuffer[320*200];

void clear_memory_graphics() {
    memcpy(MEMORY_GRAPHICS, wallpaper, sizeof(wallpaper));
    return;
}

void clear_back_buffer() {
    memcpy(backBuffer, wallpaper, sizeof(wallpaper));
}

void clear_screen() {
    clear_memory_graphics();
    clear_back_buffer();
    for (uint8_t i = 0; i < rowLimit; ++i) {
        for (uint8_t j = 0; j < colLimit; ++j) {
            screenChar[i][j] = 0;
            screenColor[i][j] = 0;
        }
    }
    graphics_set_cursor(0, 0);
    return;
}

void swap_buffer() {
    memcpy(MEMORY_GRAPHICS, backBuffer, sizeof(backBuffer));
    return;
}

void graphics_set_pixel(uint16_t x, uint16_t y, uint8_t color) {
    if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
    backBuffer[y * SCREEN_WIDTH + x] = color;
    return;
}

static uint8_t graphics_cursor_row = 0;
static uint8_t graphics_cursor_col = 0;

void graphics_set_cursor(uint8_t x, uint8_t y) {
    if (x >= colLimit || y >= rowLimit) return;
    graphics_cursor_col = x;
    graphics_cursor_row = y;
    return;
}

void graphics_write_char(uint8_t x, uint8_t y, char c, uint8_t color){
    uint8_t index = (uint8_t) c;
    uint16_t blockStartX = x*BLOCK_WIDTH;
    uint16_t blockStartY = y*BLOCK_HEIGHT;

    screenChar[y][x] = c;
    screenColor[y][x] = color;

    for (uint8_t dx = 0; dx < BLOCK_WIDTH; dx++) {
        for (uint8_t dy = 0; dy < BLOCK_HEIGHT; dy++) {
            graphics_set_pixel(blockStartX + dx, blockStartY + dy, wallpaper[(blockStartY + dy) * SCREEN_WIDTH + (blockStartX + dx)]);
            // graphics_set_pixel(blockStartX + dx, blockStartY + dy, DEFAULT_COLOR_BG);
        }
    }

    for(int i = 1; i < lookup[index][0]; i++) {
        graphics_set_pixel(blockStartX + (lookup[index][i] >> 4), blockStartY + (lookup[index][i] & 0x0f), color);
    }

    return;
}

void graphics_write_char_default(uint8_t x, uint8_t y, char c) {
    if (x >= colLimit || y >= rowLimit) return;
    graphics_write_char(x, y, c, DEFAULT_COLOR_FG);
    return;
}

void graphics_write_string(uint8_t x, uint8_t y, const char *str, uint8_t color) {
    if (x >= colLimit || y >= rowLimit) return;

    uint8_t startX = x;
    uint8_t startY = y;

    while (*str) {
        if (*str == '\n') {
            startX = 0;
            startY++;
            if (startY >= rowLimit) break;
        } else {
            graphics_write_char(startX, startY, *str, color);
            startX++;
            if (startX >= colLimit) {
                startX = 0;
                startY++;
                if (startY >= rowLimit) break;
            }
        }
        str++;
    }
}

void graphics_write_string_default(uint8_t x, uint8_t y, const char *str) {
    if (x >= colLimit || y >= rowLimit) return;

    graphics_write_string(x, y, str, DEFAULT_COLOR_FG);
}

void graphics_putchar(char c) {
    erase_cursor();

    if (c == '\n') {
        graphics_cursor_col = 0;
        graphics_cursor_row++;
        if (graphics_cursor_row >= rowDisplayLimit) {
            graphics_scroll();
        }
    } else if (c == '\r') {
        graphics_cursor_col = 0;
    } else if (c == '\b') {
        graphics_backspace();
    } else if (c >= 32 && c <= 126) {
        graphics_write_char(graphics_cursor_col, graphics_cursor_row, c, DEFAULT_COLOR_FG);
        graphics_cursor_col++;
        if (graphics_cursor_col >= colLimit) {
            graphics_cursor_col = 0;
            graphics_cursor_row++;
            if(graphics_cursor_row >= rowDisplayLimit) {
                graphics_scroll();
            }
        }
    }

    draw_cursor();
    swap_buffer();
}

void graphics_puts(const char* str) {
    while (*str) {
        graphics_putchar(*str);
        str++;
    }
}

void graphics_backspace() {
    erase_cursor();

    if (graphics_cursor_col > 0) {
        graphics_cursor_col--;
    } else if (graphics_cursor_row > 0) {
        graphics_cursor_row--;
        graphics_cursor_col = colLimit - 1;
    }
    
    uint16_t startX = graphics_cursor_col * BLOCK_WIDTH;
    uint16_t startY = graphics_cursor_row * BLOCK_HEIGHT;
    for (uint8_t dx = 0; dx < BLOCK_WIDTH; dx++) {
        for (uint8_t dy = 0; dy < BLOCK_HEIGHT; dy++) {
            graphics_set_pixel(startX + dx, startY + dy, wallpaper[(startY + dy) * SCREEN_WIDTH + (startX + dx)]);
            // graphics_set_pixel(startX + dx, startY + dy, DEFAULT_COLOR_BG);
        }
    }
    
    swap_buffer();
}

void graphics_scroll() {
    for (uint8_t y = 1; y < rowDisplayLimit; y++) {
        for (uint8_t x = 0; x < colLimit; x++) {
            screenChar[y - 1][x] = screenChar[y][x];
            screenColor[y - 1][x] = screenColor[y][x];
        }
    }

    for (uint8_t x = 0; x < colLimit; x++) {
        screenChar[rowDisplayLimit - 1][x] = 0;
        screenColor[rowDisplayLimit - 1][x] = DEFAULT_COLOR_BG;
    }

    for (uint8_t y = 0; y < rowDisplayLimit; y++) {
        for (uint8_t x = 0; x < colLimit; x++) {
            uint16_t startX = x * BLOCK_WIDTH;
            uint16_t startY = y * BLOCK_HEIGHT;
            for (uint8_t dx = 0; dx < BLOCK_WIDTH; dx++) {
                for (uint8_t dy = 0; dy < BLOCK_HEIGHT; dy++) {
                    graphics_set_pixel(startX + dx, startY + dy, wallpaper[(startY + dy) * SCREEN_WIDTH + (startX + dx)]);
                    // graphics_set_pixel(startX + dx, startY + dy, DEFAULT_COLOR_BG);
                }
            }
        }
    }

    for (uint8_t y = 0; y < rowDisplayLimit; y++) {
        for (uint8_t x = 0; x < colLimit; x++) {
            if (screenChar[y][x] != 0) {
                graphics_write_char(x, y, screenChar[y][x], screenColor[y][x]);
            }
        }
    }

    graphics_cursor_row = rowDisplayLimit - 1;
    graphics_cursor_col = 0;

    swap_buffer();
}

void graphics_set_block(uint8_t x, uint8_t y, uint8_t color) {
    if (x >= colLimit || y >= rowLimit) return;

    uint16_t startX = x * BLOCK_WIDTH;
    uint16_t startY = y * BLOCK_HEIGHT;

    for (uint8_t dx = 0; dx < BLOCK_WIDTH; dx++) {
        for (uint8_t dy = 0; dy < BLOCK_HEIGHT; dy++) {
            graphics_set_pixel(startX + dx, startY + dy, color);
        }
    }
}

void draw_cursor() {
    uint16_t startX = graphics_cursor_col * BLOCK_WIDTH;
    uint16_t startY = graphics_cursor_row * BLOCK_HEIGHT;

    for (uint8_t dy = 0; dy < BLOCK_HEIGHT; dy++) {
        graphics_set_pixel(startX, startY + dy, CURSOR_COLOR);
    }
}

void erase_cursor() {
    uint16_t startX = graphics_cursor_col * BLOCK_WIDTH;
    uint16_t startY = graphics_cursor_row * BLOCK_HEIGHT;

    for (uint8_t dy = 0; dy < BLOCK_HEIGHT; dy++) {
        graphics_set_pixel(startX, startY + dy, wallpaper[(startY + dy) * SCREEN_WIDTH + startX]);
        // graphics_set_pixel(startX, startY + dy, DEFAULT_COLOR_BG);
    }
}
