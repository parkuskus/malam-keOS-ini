#ifndef _VIDEO_PLAYER_H
#define _VIDEO_PLAYER_H

#include <stdint.h>
#include <stdbool.h>

/**
 * Play ASCII video animation
 * This will display pre-rendered ASCII frames from WebM video
 * 
 * @param start_row Starting row position (0-24)
 * @param start_col Starting column position (0-79)
 * @param color VGA color code (e.g., 0x0F for white)
 */
void play_ascii_video(uint8_t start_row, uint8_t start_col, uint8_t color);

/**
 * Delay in milliseconds (approximate)
 * Uses busy-wait loop
 * 
 * @param ms Milliseconds to delay
 */
void delay_ms(uint32_t ms);

#endif
