#ifndef _FRAMEBUFFER_H
#define _FRAMEBUFFER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define FRAMEBUFFER_MEMORY_OFFSET ((uint8_t *)0xC00B8000)
#define CURSOR_PORT_CMD 0x03D4
#define CURSOR_PORT_DATA 0x03D5

/**
 * Called by timer interrupt to handle cursor blinking
 */
void framebuffer_timer_tick(void);

// Scrollback buffer configuration
#define SCROLLBACK_LINES 100  // Total lines to keep in history (including visible 25)
#define VGA_WIDTH 80
#define VGA_HEIGHT 25

/**
 * Terminal framebuffer
 * Resolution: 80x25
 * Starting at FRAMEBUFFER_MEMORY_OFFSET,
 * - Even number memory: Character, 8-bit
 * - Odd number memory:  Character color lower 4-bit, Background color upper 4-bit
 */

/**
 * Set framebuffer character and color with corresponding parameter values.
 * More details: https://en.wikipedia.org/wiki/BIOS_color_attributes
 *
 * @param row Vertical location (index start 0)
 * @param col Horizontal location (index start 0)
 * @param c   Character
 * @param fg  Foreground / Character color
 * @param bg  Background color
 */
void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg);

/**
 * Set cursor to specified location. Row and column starts from 0
 *
 * @param r row
 * @param c column
 */
void framebuffer_set_cursor(uint8_t r, uint8_t c);

/**
 * Set all cell in framebuffer character to 0x00 (empty character)
 * and color to 0x07 (gray character & black background)
 * Extra note: It's allowed to use different color palette for this
 *
 */
void framebuffer_clear(void);

extern uint8_t fb_cursor_row, fb_cursor_col;

void fb_scroll_up(uint8_t lines);

// Kernel-side print routine
void fb_puts(uint8_t *row, uint8_t *col, const char *str, uint8_t color);

void puts(const char *str, uint32_t len, uint8_t color) ;

void puts_bg(const char *str, uint32_t len, uint8_t fg_color, uint8_t bg_color);

void putchar(char c, uint8_t color);

void fb_put_hex(uint8_t *row, uint8_t *col, uint32_t val, uint8_t attr);

// Scrollback buffer functions
void fb_scrollback_init(void);
void fb_scrollback_scroll_up(void);    // Scroll view up (see older content)
void fb_scrollback_scroll_down(void);  // Scroll view down (see newer content)
void fb_scrollback_handle_key(uint8_t scancode);
bool fb_is_in_scrollback(void);        // Check if currently viewing scrollback

// Graphics mode control
void framebuffer_enable_graphics_mode(void);
void framebuffer_disable_graphics_mode(void);

// Switch to VGA text mode (80x25)
void switch_to_text_mode(void);

#endif