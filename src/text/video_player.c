// RLE-based Video Player for Bad Apple
// Decodes RLE-compressed frames and displays them
// This allows playing all 6572 frames without crashing!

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

// Decode a single RLE-compressed frame and display it
// RLE format: [count, char] pairs
// count = number of repetitions, char = ASCII character
static void decode_and_display_frame(uint32_t frame_idx, uint8_t start_row, uint8_t start_col, uint8_t color) {
    // Get frame data bounds from offset table
    uint32_t start_offset = video_frame_offsets[frame_idx];
    uint32_t end_offset = video_frame_offsets[frame_idx + 1];
    
    uint8_t row = start_row;
    uint8_t col = start_col;
    uint32_t chars_in_row = 0;
    
    // Process RLE data
    for (uint32_t i = start_offset; i < end_offset; i += 2) {
        uint8_t count = video_rle_data[i];
        uint8_t ch = video_rle_data[i + 1];
        
        // Output 'count' copies of 'ch'
        for (uint8_t j = 0; j < count; j++) {
            // Write character to framebuffer
            if (row < 25 && col < 80) {
                framebuffer_write(row, col, ch, color, 0x00);
            }
            
            col++;
            chars_in_row++;
            
            // Move to next row after VIDEO_WIDTH (80) characters
            if (chars_in_row >= VIDEO_WIDTH) {
                row++;
                col = start_col;
                chars_in_row = 0;
                
                // Stop if we've filled all rows
                if (row >= start_row + VIDEO_HEIGHT) {
                    return;
                }
            }
        }
    }
}

void play_ascii_video(uint8_t start_row, uint8_t start_col, uint8_t color) {
    // Loop through all frames
    for (uint32_t frame_idx = 0; frame_idx < VIDEO_FRAME_COUNT; frame_idx++) {
        // Clear screen for new frame
        framebuffer_clear();
        
        // Decode and display RLE-compressed frame
        decode_and_display_frame(frame_idx, start_row, start_col, color);
        
        // Delay according to video FPS (~30fps = 33ms delay)
        delay_ms(VIDEO_FRAME_DELAY_MS);
    }
}
