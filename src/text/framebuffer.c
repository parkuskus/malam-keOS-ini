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
