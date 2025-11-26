#include "command-shell.h"

// Musical notes (in Hz)
#define NOTE_C4  262
#define NOTE_D4  294
#define NOTE_E4  330
#define NOTE_F4  349
#define NOTE_G4  392
#define NOTE_A4  440
#define NOTE_B4  494
#define NOTE_C5  523

int main(void) {
    syscall_puts("Speaker Test - Playing musical scale...\n", 41, 0x0B);
    
    // Play a simple musical scale (C major)
    uint32_t notes[] = {NOTE_C4, NOTE_D4, NOTE_E4, NOTE_F4, NOTE_G4, NOTE_A4, NOTE_B4, NOTE_C5};
    const char* note_names[] = {"C4", "D4", "E4", "F4", "G4", "A4", "B4", "C5"};
    
    for (int i = 0; i < 8; i++) {
        syscall_puts("Playing ", 8, 0x0E);
        syscall_puts(note_names[i], 2, 0x0F);
        syscall_puts("...\n", 4, 0x0E);
        
        syscall_speaker_beep(notes[i], 300); // 300ms per note
        
        // Small pause between notes
        for (volatile uint32_t j = 0; j < 1000000; j++);
    }
    
    syscall_puts("\nPlaying continuous tone for 2 seconds...\n", 43, 0x0B);
    syscall_speaker_play(440); // A4 note
    
    // Wait ~2 seconds
    for (volatile uint32_t i = 0; i < 20000000; i++);
    
    syscall_speaker_stop();
    syscall_puts("Speaker test complete!\n", 23, 0x0A);
    
    return 0;
}
