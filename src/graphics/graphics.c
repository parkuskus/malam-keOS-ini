#include "header/graphics/graphics.h"
#include "header/cpu/portio.h"
#include "header/graphics/font.h"
#include "header/graphics/wallpaper.h"
#include "header/stdlib/string.h"

// Helper: write index+data to VGA registers
static inline void out2(uint16_t port, uint16_t data) {
    out(port, (uint8_t)(data & 0xFF));
    out(port + 1, (uint8_t)((data >> 8) & 0xFF));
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
    36, 15, 20, 0, 0, 0, 54, 21, 41, 21, 6, 9,
    62, 60, 62, 32, 11, 16, 8, 2, 4, 26, 8, 12,
    45, 18, 26, 50, 20, 31, 59, 27, 50, 15, 4, 6,
    40, 18, 23, 53, 22, 35, 35, 17, 25, 56, 24, 40,
    29, 15, 16, 3, 0, 3, 32, 16, 18, 35, 13, 18,
    10, 5, 5, 60, 28, 54, 41, 31, 34, 3, 1, 1,
    47, 19, 28, 14, 9, 10, 52, 43, 52, 29, 9, 14,
    13, 3, 6, 54, 21, 35, 18, 5, 8, 19, 11, 13,
    27, 14, 20, 39, 15, 21, 45, 17, 35, 36, 18, 20,
    23, 9, 12, 24, 7, 11, 5, 2, 2, 55, 23, 38,
    42, 19, 24, 26, 13, 14, 43, 40, 43, 41, 12, 29,
    36, 14, 19, 49, 29, 49, 32, 17, 20, 2, 0, 1,
    21, 12, 14, 40, 20, 23, 56, 22, 37, 34, 11, 17,
    23, 12, 13, 10, 2, 4, 36, 18, 21, 39, 20, 22,
    11, 7, 7, 43, 20, 25, 59, 55, 56, 1, 1, 1,
    8, 3, 4, 42, 26, 40, 35, 14, 21, 6, 2, 3,
    53, 21, 33, 19, 7, 9, 30, 15, 17, 38, 14, 20,
    40, 16, 22, 31, 10, 15, 20, 17, 20, 44, 20, 32,
    3, 0, 2, 61, 56, 60, 56, 32, 45, 54, 42, 46,
    46, 19, 27, 28, 8, 13, 56, 24, 39, 13, 7, 8,
    50, 22, 41, 34, 17, 19, 20, 4, 10, 42, 18, 30,
    42, 17, 23, 33, 21, 28, 20, 6, 9, 8, 1, 3,
    50, 21, 32, 19, 9, 11, 44, 18, 25, 17, 9, 11,
    19, 5, 8, 48, 20, 29, 27, 8, 13, 1, 0, 0,
    53, 23, 41, 57, 38, 49, 30, 16, 19, 25, 10, 14,
    6, 1, 3, 59, 47, 56, 57, 22, 38, 50, 21, 36,
    23, 6, 10, 39, 15, 21, 27, 14, 15, 59, 27, 52,
    38, 13, 23, 55, 27, 52, 33, 12, 16, 50, 20, 30,
    22, 6, 10, 39, 17, 22, 8, 2, 9, 24, 6, 12,
    32, 30, 31, 43, 19, 41, 53, 23, 45, 34, 12, 17,
    39, 19, 22, 50, 24, 33, 31, 13, 24, 38, 19, 22,
    25, 7, 11, 59, 38, 54, 22, 11, 13, 49, 41, 46,
    44, 18, 25, 26, 15, 18, 40, 16, 25, 32, 16, 31,
    52, 39, 42, 38, 18, 22, 20, 10, 12, 16, 4, 7,
    25, 14, 16, 46, 18, 27, 57, 26, 47, 55, 22, 36,
    2, 0, 1, 1, 0, 1, 17, 6, 8, 30, 8, 19,
    20, 6, 12, 41, 16, 23, 27, 11, 14, 40, 15, 32,
    14, 3, 7, 28, 9, 13, 12, 2, 5, 51, 21, 32,
    5, 3, 3, 40, 34, 38, 47, 22, 28, 11, 5, 6,
    32, 18, 23, 49, 20, 34, 5, 1, 2, 34, 15, 19,
    56, 24, 44, 33, 18, 21, 21, 8, 11, 5, 1, 6,
    48, 21, 46, 38, 19, 21, 46, 37, 40, 35, 13, 19,
    2, 0, 2, 37, 19, 21, 9, 2, 4, 32, 14, 17,
    31, 17, 20, 38, 15, 20, 27, 11, 17, 7, 1, 3,
    49, 31, 35, 11, 3, 6, 36, 14, 28, 23, 13, 16,
    1, 0, 0, 7, 2, 3, 41, 19, 23, 15, 7, 8,
    14, 4, 6, 4, 2, 2, 25, 7, 15, 38, 24, 30,
    30, 10, 15, 35, 18, 20, 27, 14, 16, 54, 49, 52,
    6, 4, 4, 43, 18, 24, 10, 3, 5, 29, 16, 19,
    15, 5, 7, 22, 11, 21, 43, 17, 24, 44, 19, 26,
    23, 7, 10, 51, 35, 50, 22, 5, 11, 31, 12, 19,
    57, 24, 41, 44, 22, 28, 4, 1, 1, 39, 15, 28,
    60, 29, 56, 57, 23, 40, 44, 20, 26, 54, 22, 36,
    3, 1, 1, 28, 8, 16, 9, 6, 7, 53, 22, 34,
    51, 28, 41, 59, 52, 58, 44, 16, 28, 47, 20, 32,
    42, 20, 24, 30, 10, 14, 37, 27, 36, 15, 11, 14,
    30, 12, 16, 52, 22, 38, 20, 7, 15, 52, 25, 37,
    20, 5, 8, 15, 4, 10, 42, 21, 39, 47, 24, 32,
    34, 10, 19, 56, 26, 43, 8, 5, 5, 45, 19, 29,
    50, 23, 43, 1, 0, 1, 49, 20, 30, 40, 16, 22,
    42, 18, 26, 5, 1, 2, 13, 6, 7, 24, 13, 15,
    32, 11, 16, 16, 8, 10, 29, 19, 27, 47, 19, 40,
    37, 16, 23, 46, 33, 45, 9, 2, 4, 36, 10, 25,
    16, 3, 8, 52, 21, 33, 7, 3, 4, 57, 44, 50};

    out(DAC_WRITE_REG, 0);
    for (int i = 0; i < 768; i += 3)
    {
        out(DAC_DATA_REG, (uint8_t)paletteArray[i]);
        out(DAC_DATA_REG, (uint8_t)paletteArray[i + 1]);
        out(DAC_DATA_REG, (uint8_t)paletteArray[i + 2]);
    }

    // Override color 255 to bright purple for text
    out(DAC_WRITE_REG, 255);
    out(DAC_DATA_REG, 55);  // Red = bright
    out(DAC_DATA_REG, 30);  // Green = medium
    out(DAC_DATA_REG, 63);  // Blue = max (purple)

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
