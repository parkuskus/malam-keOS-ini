#include "header/text/video_player.h"
#include "header/text/framebuffer.h"
#include "header/text/video_frames.h"

// Simple delay using busy wait
// Approximately calibrated for typical x86 CPU
void delay_ms(uint32_t ms) {
    // NORMAL SPEED: Standard delay multiplier
    // ~100000 iterations ≈ 1ms pada typical CPU
    volatile uint32_t total = ms * 100000;  // Normal speed
    for (volatile uint32_t i = 0; i < total; i++) {
        __asm__ volatile("nop");
    }
}

void play_ascii_video(uint8_t start_row, uint8_t start_col, uint8_t color) {
    // Loop through all frames
    for (uint32_t frame_idx = 0; frame_idx < VIDEO_FRAME_COUNT; frame_idx++) {
        // Clear screen for new frame
        framebuffer_clear();
        
        // Get current frame
        const char **frame = video_frames[frame_idx];
        
        // Display each line of the frame
        for (uint32_t line_idx = 0; line_idx < VIDEO_HEIGHT; line_idx++) {
            uint8_t row = start_row + line_idx;
            if (row >= 25) break; // Don't exceed screen
            
            const char *line = frame[line_idx];
            uint8_t col = start_col;
            
            // Display each character in the line
            for (const char *p = line; *p && col < 80; p++) {
                framebuffer_write(row, col++, *p, color, 0x00);
            }
        }
        
        // Delay according to video FPS
        delay_ms(VIDEO_FRAME_DELAY_MS);
    }
}
