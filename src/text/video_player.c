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

// Reset VGA palette to standard 16 colors for text mode
static void reset_vga_palette(void) {
    // Step 1: Reset Attribute Controller to map colors 0-15 directly
    // Read from 0x3DA to reset flip-flop
    (void)in(0x3DA);
    
    // Set ATC index 0-15 to their direct values (identity mapping)
    for (uint8_t i = 0; i < 16; i++) {
        out(0x3C0, i);        // Select ATC register i
        out(0x3C0, i);        // Set value to i (identity mapping)
    }
    
    // Enable video output (bit 5 of ATC index register)
    (void)in(0x3DA);
    out(0x3C0, 0x20);
    
    // Step 2: Set DAC palette entries 0-15 to standard CGA colors
    static const uint8_t palette16[48] = {
        0x00, 0x00, 0x00,  // 0: Black
        0x00, 0x00, 0x2A,  // 1: Blue
        0x00, 0x2A, 0x00,  // 2: Green
        0x00, 0x2A, 0x2A,  // 3: Cyan
        0x2A, 0x00, 0x00,  // 4: Red
        0x2A, 0x00, 0x2A,  // 5: Magenta
        0x2A, 0x15, 0x00,  // 6: Brown
        0x2A, 0x2A, 0x2A,  // 7: Light Gray
        0x15, 0x15, 0x15,  // 8: Dark Gray
        0x15, 0x15, 0x3F,  // 9: Light Blue
        0x15, 0x3F, 0x15,  // 10: Light Green
        0x15, 0x3F, 0x3F,  // 11: Light Cyan
        0x3F, 0x15, 0x15,  // 12: Light Red
        0x3F, 0x15, 0x3F,  // 13: Light Magenta
        0x3F, 0x3F, 0x15,  // 14: Yellow
        0x3F, 0x3F, 0x3F   // 15: White
    };
    
    out(0x3C8, 0);  // Start at color index 0
    for (int i = 0; i < 48; i++) {
        out(0x3C9, palette16[i]);
    }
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
// For high contrast: non-space chars are bright, spaces are black background
static void decode_and_display_frame_ascii(uint32_t frame_idx, uint8_t color) {
    uint32_t start_offset = video_frame_offsets[frame_idx];
    uint32_t end_offset = video_frame_offsets[frame_idx + 1];
    
    uint32_t screen_pos = 0;
    
    for (uint32_t i = start_offset; i < end_offset && screen_pos < 2000; i += 2) {
        uint8_t count = video_rle_data[i];
        uint8_t ch = video_rle_data[i + 1];
        
        for (uint32_t j = 0; j < count && screen_pos < 2000; j++) {
            VGA_TEXT_MEMORY[screen_pos * 2] = ch;
            VGA_TEXT_MEMORY[screen_pos * 2 + 1] = color;
            screen_pos++;
        }
    }
}

// Decode frame using block characters for high contrast black/white
// Non-space = white block, space = black
static void decode_and_display_frame_blocks(uint32_t frame_idx) {
    uint32_t start_offset = video_frame_offsets[frame_idx];
    uint32_t end_offset = video_frame_offsets[frame_idx + 1];
    
    uint32_t screen_pos = 0;
    
    for (uint32_t i = start_offset; i < end_offset && screen_pos < 2000; i += 2) {
        uint8_t count = video_rle_data[i];
        uint8_t ch = video_rle_data[i + 1];
        
        for (uint32_t j = 0; j < count && screen_pos < 2000; j++) {
            if (ch == ' ' || ch == 0x20) {
                // Space = black background
                VGA_TEXT_MEMORY[screen_pos * 2] = ' ';
                VGA_TEXT_MEMORY[screen_pos * 2 + 1] = 0x00;  // Black on black
            } else {
                // Non-space = bright white block
                VGA_TEXT_MEMORY[screen_pos * 2] = BLOCK_CHAR;
                VGA_TEXT_MEMORY[screen_pos * 2 + 1] = 0x0F;  // White on black
            }
            screen_pos++;
        }
    }
}

// Play video with original ASCII art characters (needs VGA font)
// use_blocks: 0 = ASCII art, 1 = block characters (no font needed)
void play_ascii_video_ex(uint8_t start_row, uint8_t start_col, uint8_t color, uint8_t use_blocks) {
    (void)start_row;
    (void)start_col;
    
    volatile uint8_t *vga = (volatile uint8_t *)0xC00B8000;
    (void)vga;
    
    // Reset VGA palette to standard colors (fixes color issues after graphics mode)
    reset_vga_palette();
    
    // Wait for VGA to stabilize after mode switch
    for (int w = 0; w < 10; w++) {
        wait_vretrace();
    }
    
    // Additional I/O delay
    for (int r = 0; r < 1000; r++) {
        (void)in(VGA_INPUT_STATUS);
    }
    
    // Clear screen first
    vga_text_clear();
    wait_vretrace();
    
    // Play video frames
    for (uint32_t frame = 0; frame < VIDEO_FRAME_COUNT; frame++) {
        if (use_blocks) {
            decode_and_display_frame_blocks(frame);
        } else {
            decode_and_display_frame_ascii(frame, color);
        }
        
        // Show frame counter at bottom right
        uint32_t pos = 24 * 80 + 70;
        uint8_t counter_color = use_blocks ? 0x07 : color;
        vga[pos * 2] = '0' + ((frame / 1000) % 10);
        vga[pos * 2 + 1] = counter_color;
        vga[(pos+1) * 2] = '0' + ((frame / 100) % 10);
        vga[(pos+1) * 2 + 1] = counter_color;
        vga[(pos+2) * 2] = '0' + ((frame / 10) % 10);
        vga[(pos+2) * 2 + 1] = counter_color;
        vga[(pos+3) * 2] = '0' + (frame % 10);
        vga[(pos+3) * 2 + 1] = counter_color;
        
        delay_ms(VIDEO_FRAME_DELAY_MS);
    }
    
    // Done
    vga_text_clear();
    delay_ms(500);
}

// Original function - uses ASCII art (for boot, where font is available)
void play_ascii_video(uint8_t start_row, uint8_t start_col, uint8_t color) {
    play_ascii_video_ex(start_row, start_col, color, 0);  // ASCII mode
}

// Block mode function - uses block characters (for after graphics mode, no font needed)
void play_ascii_video_blocks(void) {
    play_ascii_video_ex(0, 0, 0x0F, 1);  // Block mode
}
