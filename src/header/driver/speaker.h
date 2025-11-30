#ifndef _SPEAKER_H
#define _SPEAKER_H

#include <stdint.h>
#include <stdbool.h>

// PC Speaker ports
#define SPEAKER_PORT_TIMER2     0x42
#define SPEAKER_PORT_COMMAND    0x43
#define SPEAKER_PORT_CONTROL    0x61

// PIT (Programmable Interval Timer) frequency
#define PIT_FREQUENCY 1193180

/**
 * Initialize the PC speaker
 */
void speaker_init(void);

/**
 * Play a tone at the specified frequency
 * @param frequency Frequency in Hz (e.g., 440 for A4)
 */
void speaker_play(uint32_t frequency);

/**
 * Stop playing sound
 */
void speaker_stop(void);

/**
 * Play a beep sound
 * @param frequency Frequency in Hz
 * @param duration_ms Duration in milliseconds (approximate)
 */
void speaker_beep(uint32_t frequency, uint32_t duration_ms);

/**
 * Check if speaker is currently playing
 * @return true if speaker is on, false otherwise
 */
bool speaker_is_playing(void);

// Common musical notes (in Hz)
#define NOTE_C4  262
#define NOTE_D4  294
#define NOTE_E4  330
#define NOTE_F4  349
#define NOTE_G4  392
#define NOTE_A4  440
#define NOTE_B4  494
#define NOTE_C5  523
#define NOTE_D5  587
#define NOTE_E5  659
#define NOTE_F5  698
#define NOTE_G5  784
#define NOTE_A5  880
#define NOTE_B5  988

#endif
