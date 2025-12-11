#include "command-shell.h"

// Musical notes (in Hz)
#define C4  262
#define Cs4 277
#define D4  294
#define Ds4 311
#define E4  330
#define F4  349
#define Fs4 370
#define G4  392
#define Gs4 415
#define A4  440
#define As4 466
#define B4  494
#define C5  523
#define Cs5 554
#define D5  587
#define Ds5 622
#define E5  659
#define F5  698
#define Fs5 740
#define G5  784
#define Gs5 831
#define A5  880
#define As5 932
#define B5  988
#define C6  1047
#define D6  1175
#define E6  1319
#define REST 0

// Note durations (arbitrary units for delay loops)
// These values are passed to speaker_beep which multiplies by 10000 internally
#define WHOLE 20000      // Much longer notes
#define HALF 10000       
#define QUARTER 5000     
#define EIGHTH 2500      
#define SIXTEENTH 1250   

// Timing constants
#define REST_MULTIPLIER 1500     // Multiplier for rest duration (matches speaker_beep internal)
#define NOTE_GAP_DELAY 30000    // ~50ms gap between notes for smooth transitions

struct Note {
    uint32_t freq;
    uint32_t duration;
};

struct Note grm[] = {

    // ==== SECTION 1 ====
    {G4, EIGHTH}, {G4, EIGHTH}, {G4, QUARTER}, {G4, EIGHTH},
    {C5, QUARTER}, {C5, QUARTER}, {G4, QUARTER},

    {REST, EIGHTH},

    {B4, QUARTER}, {C5, QUARTER}, {A4, EIGHTH},
    {G4, QUARTER}, {G4, QUARTER},

    {REST, QUARTER},

    {F4, QUARTER}, {C5, QUARTER}, {C5, QUARTER},
    {A4, EIGHTH}, {G4, QUARTER}, {G4, QUARTER},

    {REST, HALF},


    // ==== SECTION 2 ====
    {F4, QUARTER}, {C5, QUARTER}, {C5, QUARTER},
    {A4, QUARTER}, {G4, EIGHTH},

    {G4, EIGHTH}, {G4, QUARTER}, {G4, QUARTER},

    {REST, QUARTER},

    {F4, QUARTER}, {C5, QUARTER}, {C5, EIGHTH},
    {A4, QUARTER}, {G4, QUARTER}, {G4, QUARTER},

    {REST, HALF},


    // ==== SECTION 3 ====
    {F4, QUARTER}, {C5, QUARTER}, {C5, QUARTER},
    {A4, QUARTER}, {G4, QUARTER}, {G4, QUARTER},

    {REST, EIGHTH},

    {F4, QUARTER}, {C5, QUARTER}, {C5, EIGHTH},
    {G4, QUARTER}, {F4, EIGHTH}, {G4, QUARTER},

    {REST, HALF},


    // ==== SECTION 4 (Build Up) ====
    {F4, EIGHTH}, {F4, EIGHTH}, {F4, QUARTER}, {F4, QUARTER},
    {A4, QUARTER}, {B4, QUARTER}, {A4, EIGHTH},

    {REST, EIGHTH},

    {G4, QUARTER}, {G4, QUARTER}, {F4, QUARTER},
    {F4, EIGHTH}, {G4, QUARTER}, {A4, QUARTER},

    {REST, HALF},


    // ==== SECTION 5 ====
    {B4, QUARTER}, {C5, QUARTER}, {A4, QUARTER},
    {G4, EIGHTH}, {G4, QUARTER},

    {REST, EIGHTH},

    {F4, QUARTER}, {C5, QUARTER}, {C5, EIGHTH},
    {A4, QUARTER}, {G4, QUARTER}, {G4, QUARTER},

    {REST, HALF},


    // ==== SECTION 6 ====
    {F4, QUARTER}, {C5, QUARTER}, {C5, QUARTER},
    {A4, QUARTER}, {G4, QUARTER},

    {G4, QUARTER}, {G4, QUARTER}, {G4, QUARTER},

    {REST, EIGHTH},

    {F4, QUARTER}, {C5, QUARTER}, {C5, QUARTER},
    {A4, QUARTER}, {G4, QUARTER}, {G4, QUARTER},

    {REST, HALF},


    // ==== FINAL SECTION ====
    {F4, EIGHTH}, {F4, EIGHTH}, {F4, QUARTER}, {F4, QUARTER},
    {G4, QUARTER}, {A4, QUARTER}, {B4, QUARTER}, {A4, QUARTER}, {G4, QUARTER},

    {REST, QUARTER},

    {G4, QUARTER}, {F4, QUARTER}, {F4, EIGHTH},
    {G4, QUARTER}, {F4, QUARTER},

    {REST, WHOLE},

    {REST, 0}
};

// "Happy Birthday" melody
struct Note happy_birthday[] = {
    {G4, EIGHTH}, {G4, EIGHTH}, {A4, QUARTER}, {G4, QUARTER}, {C5, QUARTER}, {B4, HALF},
    {G4, EIGHTH}, {G4, EIGHTH}, {A4, QUARTER}, {G4, QUARTER}, {D5, QUARTER}, {C5, HALF},
    {G4, EIGHTH}, {G4, EIGHTH}, {G5, QUARTER}, {E5, QUARTER}, {C5, QUARTER}, {B4, QUARTER}, {A4, QUARTER},
    {F5, EIGHTH}, {F5, EIGHTH}, {E5, QUARTER}, {C5, QUARTER}, {D5, QUARTER}, {C5, HALF},
    {REST, 0}
};

// "Twinkle Twinkle Little Star"
struct Note twinkle[] = {
    {C4, QUARTER}, {C4, QUARTER}, {G4, QUARTER}, {G4, QUARTER},
    {A4, QUARTER}, {A4, QUARTER}, {G4, HALF},
    {F4, QUARTER}, {F4, QUARTER}, {E4, QUARTER}, {E4, QUARTER},
    {D4, QUARTER}, {D4, QUARTER}, {C4, HALF},
    {G4, QUARTER}, {G4, QUARTER}, {F4, QUARTER}, {F4, QUARTER},
    {E4, QUARTER}, {E4, QUARTER}, {D4, HALF},
    {G4, QUARTER}, {G4, QUARTER}, {F4, QUARTER}, {F4, QUARTER},
    {E4, QUARTER}, {E4, QUARTER}, {D4, HALF},
    {C4, QUARTER}, {C4, QUARTER}, {G4, QUARTER}, {G4, QUARTER},
    {A4, QUARTER}, {A4, QUARTER}, {G4, HALF},
    {F4, QUARTER}, {F4, QUARTER}, {E4, QUARTER}, {E4, QUARTER},
    {D4, QUARTER}, {D4, QUARTER}, {C4, HALF},
    {REST, 0}
};

// "Super Mario Bros" main theme (simplified)
struct Note mario[] = {
    {E5, EIGHTH}, {E5, EIGHTH}, {REST, EIGHTH}, {E5, EIGHTH},
    {REST, EIGHTH}, {C5, EIGHTH}, {E5, QUARTER},
    {G5, HALF}, {REST, QUARTER}, {G4, HALF},
    {C5, QUARTER}, {REST, EIGHTH}, {G4, QUARTER}, {REST, EIGHTH},
    {E4, QUARTER}, {REST, EIGHTH}, {A4, QUARTER},
    {B4, QUARTER}, {As4, EIGHTH}, {A4, QUARTER},
    {G4, EIGHTH}, {E5, EIGHTH}, {G5, EIGHTH}, {A5, QUARTER},
    {F5, EIGHTH}, {G5, EIGHTH}, {REST, EIGHTH}, {E5, EIGHTH},
    {C5, EIGHTH}, {D5, EIGHTH}, {B4, QUARTER},
    {REST, 0}
};

// "Star Wars" Imperial March
struct Note imperial[] = {
    {A4, HALF}, {A4, HALF}, {A4, HALF},
    {F4, QUARTER+EIGHTH}, {C5, SIXTEENTH},
    {A4, HALF}, {F4, QUARTER+EIGHTH}, {C5, SIXTEENTH}, {A4, WHOLE},
    {E5, HALF}, {E5, HALF}, {E5, HALF},
    {F5, QUARTER+EIGHTH}, {C5, SIXTEENTH},
    {Gs4, HALF}, {F4, QUARTER+EIGHTH}, {C5, SIXTEENTH}, {A4, WHOLE},
    {REST, 0}
};

// "Nokia Ringtone"
struct Note nokia[] = {
    {E5, EIGHTH}, {D5, EIGHTH}, {Fs4, QUARTER}, {Gs4, QUARTER},
    {Cs5, EIGHTH}, {B4, EIGHTH}, {D4, QUARTER}, {E4, QUARTER},
    {B4, EIGHTH}, {A4, EIGHTH}, {Cs4, QUARTER}, {E4, QUARTER},
    {A4, HALF},
    {REST, 0}
};

// "Take On Me" by A-ha (intro)
struct Note take_on_me[] = {
    {Fs5, EIGHTH}, {Fs5, EIGHTH}, {D5, EIGHTH}, {B4, EIGHTH},
    {REST, EIGHTH}, {B4, EIGHTH}, {REST, EIGHTH}, {E5, EIGHTH},
    {REST, EIGHTH}, {E5, EIGHTH}, {REST, EIGHTH}, {E5, EIGHTH},
    {Gs5, EIGHTH}, {Gs5, EIGHTH}, {A5, EIGHTH}, {B5, EIGHTH},
    {A5, EIGHTH}, {A5, EIGHTH}, {A5, EIGHTH}, {E5, EIGHTH},
    {REST, EIGHTH}, {D5, EIGHTH}, {REST, EIGHTH}, {Fs5, EIGHTH},
    {REST, EIGHTH}, {Fs5, EIGHTH}, {REST, EIGHTH}, {Fs5, EIGHTH},
    {E5, EIGHTH}, {E5, EIGHTH}, {Fs5, EIGHTH}, {E5, EIGHTH},
    {REST, 0}
};

// "Megalovania" (Undertale) - opening riff
struct Note megalovania[] = {
    {D4, SIXTEENTH}, {D4, SIXTEENTH}, {D5, EIGHTH},
    {A4, EIGHTH+SIXTEENTH}, {REST, SIXTEENTH},
    {Gs4, EIGHTH}, {G4, EIGHTH},
    {F4, EIGHTH}, {D4, SIXTEENTH}, {F4, SIXTEENTH}, {G4, SIXTEENTH},
    {REST, 0}
};

void play_melody(struct Note *melody, const char *title) {
    syscall_puts("\nPlaying: ", 10, 0x0F);
    syscall_puts(title, strlen_local(title), 0x0F);
    syscall_puts("\n", 1, 0x0F);
    
    for (int i = 0; melody[i].duration != 0; i++) {
        if (melody[i].freq == REST) {
            // Rest - just delay
            for (volatile uint32_t j = 0; j < melody[i].duration * REST_MULTIPLIER; j++);
        } else {
            syscall_speaker_beep(melody[i].freq, melody[i].duration);
        }
        
        // Gap between notes for clearer separation
        for (volatile uint32_t j = 0; j < NOTE_GAP_DELAY; j++);
        
        // Check for 'q' to quit
        char c = syscall_getchar_nonblock();
        if (c == 'q' || c == 'Q') {
            syscall_speaker_stop();
            syscall_puts("\nStopped.\n", 10, 0x0F);
            return;
        }
    }
    
    syscall_puts("Done!\n", 6, 0x0F);
}

void show_menu(void) {
    syscall_clear_screen();
    syscall_puts("\n=== MUSIC PLAYER ===\n\n", 23, 0x0F);
    syscall_puts("1. Happy Birthday\n", 18, 0x0F);
    syscall_puts("2. Twinkle Twinkle Little Star\n", 31, 0x0F);
    syscall_puts("3. Super Mario Bros\n", 20, 0x0F);
    syscall_puts("4. Star Wars Imperial March\n", 28, 0x0F);
    syscall_puts("5. Nokia Ringtone\n", 18, 0x0F);
    syscall_puts("6. Take On Me\n", 14, 0x0F);
    syscall_puts("7. Megalovania\n", 15, 0x0F);
    syscall_puts("8. Garam & Madu\n", 16, 0x0F);
    syscall_puts("Q. Quit\n\n", 9, 0x0F);
    syscall_puts("Press Q during playback to stop.\n", 33, 0x0F);
    syscall_puts("\nSelect song: ", 14, 0x0F);
}

int main(void) {
    bool should_exit = false;
    
    while (!should_exit) {
        show_menu();
        
        char choice = syscall_getchar();
        syscall_putchar(choice, 0x0F);
        syscall_puts("\n", 1, 0x0F);
        
        switch (choice) {
            case '1':
                play_melody(happy_birthday, "Happy Birthday");
                break;
            case '2':
                play_melody(twinkle, "Twinkle Twinkle Little Star");
                break;
            case '3':
                play_melody(mario, "Super Mario Bros");
                break;
            case '4':
                play_melody(imperial, "Star Wars Imperial March");
                break;
            case '5':
                play_melody(nokia, "Nokia Ringtone");
                break;
            case '6':
                play_melody(take_on_me, "Take On Me");
                break;
            case '7':
                play_melody(megalovania, "Megalovania");
                break;
            case '8':
                play_melody(grm, "Garam & Madu");
                break;
            case 'q':
            case 'Q':
                syscall_speaker_stop();  // Make sure speaker is stopped
                syscall_puts("\nExiting music player...\n", 25, 0x0F);
                // Small delay to ensure message is visible
                for (volatile uint32_t i = 0; i < 1000000; i++);
                should_exit = true;
                break;
            default:
                syscall_puts("\nInvalid choice!\n", 17, 0x0F);
                for (volatile uint32_t i = 0; i < 5000000; i++);
                break;
        }
        
        if (choice >= '1' && choice <= '7') {
            syscall_puts("\nPress any key to continue...", 29, 0x0F);
            syscall_getchar();
        }
    }
    
    // Final cleanup
    syscall_speaker_stop();
    return 0;
}
