#include "header/keyboard.h"
#include "header/text/framebuffer.h"
#include "header/interrupt.h"     // pic_ack(), konstanta IRQ
#include "header/cpu/portio.h"    // in()/out() untuk I/O port
#include <stdbool.h>
#include <stdint.h>

#define KBD_DATA_PORT   0x60
#define PIC1_DATA_PORT  0x21
#define IRQ_KEYBOARD    1

/* ===== Ring buffer (256 byte) ===== */
#define KBD_BUF_SIZE 256
static volatile char kbd_buf[KBD_BUF_SIZE];
static volatile uint16_t kbd_head = 0, kbd_tail = 0;

/* ===== Keyboard state ===== */
static volatile bool shift_pressed = false;
static volatile bool caps_lock_on = false;
static volatile bool ctrl_pressed = false;

static inline bool kbd_buf_push(char c) {
    uint16_t next = (kbd_head + 1) & (KBD_BUF_SIZE - 1);
    if (next == kbd_tail) return false;  // full -> drop
    kbd_buf[kbd_head] = c;
    kbd_head = next;
    return true;
}
static inline bool kbd_buf_pop(char *out) {
    if (kbd_head == kbd_tail) return false;  // empty
    *out = kbd_buf[kbd_tail];
    kbd_tail = (kbd_tail + 1) & (KBD_BUF_SIZE - 1);
    return true;
}

/* ===== Scancode Set 1 (lowercase/no shift) ===== */
static const char scancode_set1[128] = {
    [0x01] = 0,     // ESC
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4',
    [0x06] = '5', [0x07] = '6', [0x08] = '7', [0x09] = '8',
    [0x0A] = '9', [0x0B] = '0', [0x0C] = '-', [0x0D] = '=',
    [0x0E] = '\b', // Backspace
    [0x0F] = '\t', // Tab
    [0x10] = 'q', [0x11] = 'w', [0x12] = 'e', [0x13] = 'r',
    [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']',
    [0x1C] = '\n', // Enter
   /*0x1D Ctrl*/    [0x1E] = 'a', [0x1F] = 's',
    [0x20] = 'd', [0x21] = 'f', [0x22] = 'g', [0x23] = 'h',
    [0x24] = 'j', [0x25] = 'k', [0x26] = 'l', [0x27] = ';',
    [0x28] = '\'', [0x29] = '`',
   /*0x2A LShift*/  [0x2B] = '\\',
    [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c', [0x2F] = 'v',
    [0x30] = 'b', [0x31] = 'n', [0x32] = 'm', [0x33] = ',',
    [0x34] = '.', [0x35] = '/',
    [0x39] = ' ',  // Space
};

/* ===== Scancode Set 1 (with Shift pressed) ===== */
static const char scancode_set1_shift[128] = {
    [0x01] = 0,     // ESC
    [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$',
    [0x06] = '%', [0x07] = '^', [0x08] = '&', [0x09] = '*',
    [0x0A] = '(', [0x0B] = ')', [0x0C] = '_', [0x0D] = '+',
    [0x0E] = '\b', // Backspace
    [0x0F] = '\t', // Tab
    [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E', [0x13] = 'R',
    [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
    [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}',
    [0x1C] = '\n', // Enter
   /*0x1D Ctrl*/    [0x1E] = 'A', [0x1F] = 'S',
    [0x20] = 'D', [0x21] = 'F', [0x22] = 'G', [0x23] = 'H',
    [0x24] = 'J', [0x25] = 'K', [0x26] = 'L', [0x27] = ':',
    [0x28] = '"', [0x29] = '~',
   /*0x2A LShift*/  [0x2B] = '|',
    [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C', [0x2F] = 'V',
    [0x30] = 'B', [0x31] = 'N', [0x32] = 'M', [0x33] = '<',
    [0x34] = '>', [0x35] = '?',
    [0x39] = ' ',  // Space
};

void keyboard_init(void) {
    /* Unmask IRQ1 di PIC1 (clear bit 1 pada mask) */
    uint8_t mask = in(PIC1_DATA_PORT);
    mask &= ~(1 << IRQ_KEYBOARD);
    out(PIC1_DATA_PORT, mask);
}

void itoa(int value, char *str) {
    char temp[16];
    int i = 0, j = 0;
    if (value == 0) {
        str[j++] = '0';
    } else {
        while (value > 0) {
            temp[i++] = '0' + (value % 10);
            value /= 10;
        }
        while (i > 0)
            str[j++] = temp[--i];
    }
    str[j] = '\0';
}

// static volatile int keyboard_irq_counter = 0;
void keyboard_isr(void) {

    // keyboard_irq_counter++;

    // if ((keyboard_irq_counter % 10) == 0) {
    //     char buf[16];
    //     itoa(keyboard_irq_counter, buf); // Convert integer to string
    //     fb_puts(&fb_cursor_row, &fb_cursor_col, buf, 0xA); // Print on framebuffer
    // }

    // fb_puts(&fb_cursor_row, &fb_cursor_col, "interupsi keyboard diterima\n", 0xA);

    /* Saat IRQ1 datang, data sudah siap di port 0x60 */
    uint8_t sc = in(KBD_DATA_PORT);

    /* Handle Shift key press and release */
    if (sc == 0x2A || sc == 0x36) {  // Left Shift (0x2A) or Right Shift (0x36) pressed
        shift_pressed = true;
        pic_ack(IRQ_KEYBOARD);
        return;
    }
    if (sc == 0xAA || sc == 0xB6) {  // Left Shift (0xAA) or Right Shift (0xB6) released
        shift_pressed = false;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    /* Handle Ctrl key press and release */
    if (sc == 0x1D) {  // Left Ctrl pressed
        ctrl_pressed = true;
        pic_ack(IRQ_KEYBOARD);
        return;
    }
    if (sc == 0x9D) {  // Left Ctrl released
        ctrl_pressed = false;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    /* Handle Caps Lock toggle */
    if (sc == 0x3A) {  // Caps Lock pressed
        caps_lock_on = !caps_lock_on;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    /* Handle Arrow Up/Down */
    if (sc == 0x48) {  // Arrow Up
        if (ctrl_pressed) {
            // Ctrl + Arrow Up: scrollback
            fb_scrollback_handle_key(sc);
        } else {
            // Arrow Up: send special code for command history
            kbd_buf_push(0x10);  // Special code for up arrow
        }
        pic_ack(IRQ_KEYBOARD);
        return;
    }
    if (sc == 0x50) {  // Arrow Down
        if (ctrl_pressed) {
            // Ctrl + Arrow Down: scrollback
            fb_scrollback_handle_key(sc);
        } else {
            // Arrow Down: send special code for command history
            kbd_buf_push(0x11);  // Special code for down arrow
        }
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    /* Handle Page Up/Down for scrollback (alternative) */
    if (sc == 0x49 || sc == 0x51) {  // Page Up/Down
        fb_scrollback_handle_key(sc);
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    /* Break-code? (bit 7 = 1) -> abaikan untuk versi sederhana */
    if (sc & 0x80) {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Don't accept regular keyboard input while in scrollback mode
    if (fb_is_in_scrollback()) {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    char ch = 0;
    if (sc < 128) {
        // Determine which character to use
        bool use_upper = shift_pressed;
        
        // For letter keys (a-z range), Caps Lock affects them
        char base_char = scancode_set1[sc];
        if (base_char >= 'a' && base_char <= 'z') {
            // Letter key: Caps Lock XOR Shift
            if (caps_lock_on) use_upper = !use_upper;
            ch = use_upper ? (base_char - 'a' + 'A') : base_char;
        } else {
            // Non-letter: only Shift affects
            ch = use_upper ? scancode_set1_shift[sc] : scancode_set1[sc];
        }
    }
    
    if (ch) (void)kbd_buf_push(ch);  // non-blocking; kalau penuh, drop

    pic_ack(IRQ_KEYBOARD);           // Wajib ACK supaya IRQ selanjutnya jalan
}

bool keyboard_read_char(char *out) {
    return kbd_buf_pop(out);
}

/* safe blocking read: temporarily allow interrupts while hlt-ing */
void get_keyboard_buffer(char *buf) {
    /* save original EFLAGS (we only care about IF bit) */
    unsigned int saved_flags;
    __asm__ volatile("pushf\n\tpop %0" : "=r"(saved_flags) :: "memory");

    /* Loop until a character becomes available */
    while (!keyboard_read_char(buf)) {
        /* If interrupts were originally disabled for this context, temporarily enable them.
           Using "sti; hlt; cli" ensures we will wake from an IRQ, but we return to the original IF state. */
        if ((saved_flags & 0x200) == 0) {
            __asm__ volatile("sti\n\thlt\n\tcli" ::: "memory");
        } else {
            /* If interrupts were already enabled, just hlt and wait for any interrupt. */
            __asm__ volatile("hlt" ::: "memory");
        }
        /* loop: after waking we re-check buffer */
    }

    /* Restore original interrupt state: if IF was clear, disable interrupts again */
    if ((saved_flags & 0x200) == 0) {
        __asm__ volatile("cli" ::: "memory");
    }
}

void keyboard_state_activate(void) {
    keyboard_init();
}
