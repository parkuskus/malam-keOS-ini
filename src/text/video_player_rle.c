#include "header/text/video_player.h"
#include "header/text/framebuffer.h"
#include "header/text/video_frames.h"

// Simple delay using busy wait
void delay_ms(uint32_t ms) {
    // ~100000 iterations ≈ 1ms pada typical CPU
    volatile uint32_t total = ms * 100000;
    for (volatile uint32_t i = 0; i < total; i++) {
        __asm__ volatile("nop");
    }
}

/**
 * Decode and display a single RLE-compressed frame
 * RLE format: [count, char] pairs where count is number of times to repeat char
 * 
 * @param frame_idx Frame index to display
 * @param start_row Starting row on screen
 * @param start_col Starting column on screen  
 * @param color Text color attribute
 */
static void decode_and_display_frame(uint32_t frame_idx, uint8_t start_row, uint8_t start_col, uint8_t color) {
    if (frame_idx >= VIDEO_FRAME_COUNT) return;
    
    // Get frame data bounds
    uint32_t start_offset = video_frame_offsets[frame_idx];
    uint32_t end_offset = video_frame_offsets[frame_idx + 1];
    
    // Current position in frame (0 to WIDTH*HEIGHT-1)
    uint32_t pos = 0;
    uint32_t total_pixels = VIDEO_WIDTH * VIDEO_HEIGHT;
    
    // Decode RLE data
    for (uint32_t i = start_offset; i < end_offset && pos < total_pixels; i += 2) {
        uint8_t count = video_rle_data[i];
        uint8_t ch = video_rle_data[i + 1];
        
        // Write 'count' copies of character 'ch'
        for (uint8_t j = 0; j < count && pos < total_pixels; j++) {
            uint8_t row = start_row + (pos / VIDEO_WIDTH);
            uint8_t col = start_col + (pos % VIDEO_WIDTH);
            
            if (row < 25 && col < 80) {
                framebuffer_write(row, col, (char)ch, color, 0x00);
            }
            pos++;
        }
    }
}

/**
 * Play ASCII video from RLE-compressed data
 * Optimized for Bad Apple with full frame support
 */
void play_ascii_video(uint8_t start_row, uint8_t start_col, uint8_t color) {
    // Loop through all frames
    for (uint32_t frame_idx = 0; frame_idx < VIDEO_FRAME_COUNT; frame_idx++) {
        // Clear screen for new frame
        framebuffer_clear();
        
        // Decode and display frame
        decode_and_display_frame(frame_idx, start_row, start_col, color);
        
        // Delay according to video FPS
        delay_ms(VIDEO_FRAME_DELAY_MS);
    }
}

/**
 * Play video with frame counter display (for debugging)
 */
void play_ascii_video_debug(uint8_t start_row, uint8_t start_col, uint8_t color) {
    char frame_str[16];
    
    for (uint32_t frame_idx = 0; frame_idx < VIDEO_FRAME_COUNT; frame_idx++) {
        framebuffer_clear();
        decode_and_display_frame(frame_idx, start_row, start_col, color);
        
        // Display frame counter at bottom
        uint32_t temp = frame_idx;
        int pos = 0;
        
        // Convert frame number to string
        if (temp == 0) {
            frame_str[pos++] = '0';
        } else {
            char temp_str[10];
            int temp_pos = 0;
            while (temp > 0) {
                temp_str[temp_pos++] = '0' + (temp % 10);
                temp /= 10;
            }
            // Reverse
            while (temp_pos > 0) {
                frame_str[pos++] = temp_str[--temp_pos];
            }
        }
        frame_str[pos++] = '/';
        
        // Add total frames
        temp = VIDEO_FRAME_COUNT;
        if (temp == 0) {
            frame_str[pos++] = '0';
        } else {
            char temp_str[10];
            int temp_pos = 0;
            while (temp > 0) {
                temp_str[temp_pos++] = '0' + (temp % 10);
                temp /= 10;
            }
            while (temp_pos > 0) {
                frame_str[pos++] = temp_str[--temp_pos];
            }
        }
        frame_str[pos] = '\0';
        
        // Display at row 24
        for (int i = 0; frame_str[i] && i < 16; i++) {
            framebuffer_write(24, i, frame_str[i], 0x0E, 0x00);
        }
        
        delay_ms(VIDEO_FRAME_DELAY_MS);
    }
}
