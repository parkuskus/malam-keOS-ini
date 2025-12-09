// RLE-based Video Player for Bad Apple
// Decodes RLE-compressed frames and displays them directly to VGA text memory
// Uses block characters (0xDB) which don't require font loading

#include "header/text/video_player.h"
#include "header/text/framebuffer.h"
#include "header/text/video_frames.h"
#include "header/cpu/portio.h"

// Direct VGA text mode memory access (bypasses graphics mode checks)
#define VGA_TEXT_MEMORY ((volatile uint8_t *)0xC00B8000)
#define VGA_TEXT_COLS 80
#define VGA_TEXT_ROWS 25
#define VGA_INPUT_STATUS 0x3DA

// Block character for rendering (doesn't need font)
#define BLOCK_CHAR 0xDB  // Full block character

// Wait for vertical retrace (helps VGA stabilize)
static void wait_vretrace(void) {
    // Wait for retrace to end
    while (in(VGA_INPUT_STATUS) & 0x08);
    // Wait for retrace to start
    while (!(in(VGA_INPUT_STATUS) & 0x08));
}

// Simple delay using busy wait
void delay_ms(uint32_t ms) {
    volatile uint32_t total = ms * 100000;
    for (volatile uint32_t i = 0; i < total; i++) {
        __asm__ volatile("nop");
    }
}

// Clear VGA text screen directly
static void vga_text_clear(void) {
    for (uint32_t i = 0; i < VGA_TEXT_COLS * VGA_TEXT_ROWS; i++) {
        VGA_TEXT_MEMORY[i * 2] = ' ';
        VGA_TEXT_MEMORY[i * 2 + 1] = 0x0F;
    }
}

// Decode a single RLE-compressed frame and display it with original ASCII art
static void decode_and_display_frame(uint32_t frame_idx, uint8_t color) {
    uint32_t start_offset = video_frame_offsets[frame_idx];
    uint32_t end_offset = video_frame_offsets[frame_idx + 1];
    
    uint32_t screen_pos = 0;
    
    for (uint32_t i = start_offset; i < end_offset && screen_pos < 2000; i += 2) {
        uint8_t count = video_rle_data[i];
        uint8_t ch = video_rle_data[i + 1];
        
        for (uint32_t j = 0; j < count && screen_pos < 2000; j++) {
            // Use original ASCII character (not block conversion)
            VGA_TEXT_MEMORY[screen_pos * 2] = ch;
            VGA_TEXT_MEMORY[screen_pos * 2 + 1] = color;
            screen_pos++;
        }
    }
}

void play_ascii_video(uint8_t start_row, uint8_t start_col, uint8_t color) {
    (void)start_row;
    (void)start_col;
    
    volatile uint8_t *vga = (volatile uint8_t *)0xC00B8000;
    
    // ===== Wait for VGA to stabilize after mode switch =====
    // This simulates what keyboard interrupt does
    for (int w = 0; w < 10; w++) {
        wait_vretrace();
    }
    
    // Additional I/O delay - read status register many times
    for (int r = 0; r < 1000; r++) {
        (void)in(VGA_INPUT_STATUS);
    }
    
    // Clear screen first
    vga_text_clear();
    wait_vretrace();
    
    // ===== Play video frames =====
    for (uint32_t frame = 0; frame < VIDEO_FRAME_COUNT; frame++) {
        decode_and_display_frame(frame, color);
        
        // Show frame counter at bottom
        uint32_t pos = 24 * 80 + 70;
        vga[pos * 2] = '0' + ((frame / 1000) % 10);
        vga[(pos+1) * 2] = '0' + ((frame / 100) % 10);
        vga[(pos+2) * 2] = '0' + ((frame / 10) % 10);
        vga[(pos+3) * 2] = '0' + (frame % 10);
        
        delay_ms(VIDEO_FRAME_DELAY_MS);
    }
    
    // Done
    vga_text_clear();
    delay_ms(500);
}
