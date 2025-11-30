#include "header/driver/speaker.h"
#include "header/cpu/portio.h"

static bool speaker_enabled = false;

void speaker_init(void) {
    speaker_stop();
    speaker_enabled = false;
}

void speaker_play(uint32_t frequency) {
    if (frequency == 0) {
        speaker_stop();
        return;
    }
    
    // Calculate the PIT divisor for the given frequency
    // Divisor = PIT_FREQUENCY / frequency
    uint32_t divisor = PIT_FREQUENCY / frequency;
    
    // Clamp divisor to valid range (avoid overflow)
    if (divisor > 0xFFFF) divisor = 0xFFFF;
    if (divisor < 1) divisor = 1;
    
    // Configure PIT channel 2 (speaker) to square wave mode
    // Command byte: 10110110 (0xB6)
    // - Channel 2 (bits 7-6: 10)
    // - Access mode: lobyte/hibyte (bits 5-4: 11)
    // - Mode 3: square wave generator (bits 3-1: 011)
    // - Binary mode (bit 0: 0)
    out(SPEAKER_PORT_COMMAND, 0xB6);
    
    // Send frequency divisor (low byte, then high byte)
    out(SPEAKER_PORT_TIMER2, (uint8_t)(divisor & 0xFF));
    out(SPEAKER_PORT_TIMER2, (uint8_t)((divisor >> 8) & 0xFF));
    
    // Enable speaker by setting bits 0 and 1 of port 0x61
    // Bit 0: Gate enable for timer 2
    // Bit 1: Speaker data enable
    uint8_t control = in(SPEAKER_PORT_CONTROL);
    if ((control & 0x03) != 0x03) {
        out(SPEAKER_PORT_CONTROL, control | 0x03);
    }
    
    speaker_enabled = true;
}

void speaker_stop(void) {
    // Disable speaker by clearing bits 0 and 1 of port 0x61
    uint8_t control = in(SPEAKER_PORT_CONTROL);
    out(SPEAKER_PORT_CONTROL, control & 0xFC);
    speaker_enabled = false;
}

bool speaker_is_playing(void) {
    return speaker_enabled;
}

void speaker_beep(uint32_t frequency, uint32_t duration_ms) {
    speaker_play(frequency);
    
    // Simple delay loop (approximate)
    // This is a busy-wait and not precise, but works for basic beeps
    for (volatile uint32_t i = 0; i < duration_ms * 10000; i++) {
        // Busy wait
    }
    
    speaker_stop();
}
