#include "header/keyboard.h"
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

/* ===== Scancode Set 1 (tanpa Shift/CTRL) ===== */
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

void keyboard_init(void) {
    /* Unmask IRQ1 di PIC1 (clear bit 1 pada mask) */
    uint8_t mask = in(PIC1_DATA_PORT);
    mask &= ~(1 << IRQ_KEYBOARD);
    out(PIC1_DATA_PORT, mask);
}

void keyboard_isr(void) {
    /* Saat IRQ1 datang, data sudah siap di port 0x60 */
    uint8_t sc = in(KBD_DATA_PORT);

    /* Break-code? (bit 7 = 1) -> abaikan untuk versi sederhana */
    if (sc & 0x80) {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    char ch = 0;
    if (sc < 128) ch = scancode_set1[sc];
    if (ch) (void)kbd_buf_push(ch);  // non-blocking; kalau penuh, drop

    pic_ack(IRQ_KEYBOARD);           // Wajib ACK supaya IRQ selanjutnya jalan
}

bool keyboard_read_char(char *out) {
    return kbd_buf_pop(out);
}

void get_keyboard_buffer(char *buf) {
    while (!keyboard_read_char(buf)) {
        __asm__ volatile("hlt");  // save CPU cycles until next interrupt
    }
}

void keyboard_state_activate(void) {
    keyboard_init();
}
