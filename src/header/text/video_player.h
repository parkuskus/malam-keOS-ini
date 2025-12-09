#ifndef _VIDEO_PLAYER_H
#define _VIDEO_PLAYER_H

#include <stdint.h>
#include <stdbool.h>

/**
 * Play ASCII video animation with original ASCII art characters
 * Requires VGA font to be loaded (use at boot before graphics mode)
 * 
 * @param start_row Starting row position (0-24)
 * @param start_col Starting column position (0-79)
 * @param color VGA color code (e.g., 0x0F for white)
 */
void play_ascii_video(uint8_t start_row, uint8_t start_col, uint8_t color);

/**
 * Play ASCII video using block characters (high contrast black/white)
 * Does NOT require VGA font - works after graphics mode switch
 * Uses block character (█) for non-space, black for space
 */
void play_ascii_video_blocks(void);

/**
 * Delay in milliseconds (approximate)
 * Uses busy-wait loop
 * 
 * @param ms Milliseconds to delay
 */
void delay_ms(uint32_t ms);

#endif
