#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Init: unmask IRQ1 (keyboard) di PIC1 */
void keyboard_init(void);

/* Non-blocking read satu karakter dari buffer; return true kalau ada data */
bool keyboard_read_char(char *out);

/* Dipanggil dari main_interrupt_handler() saat IRQ1 (vector = PIC1_OFFSET + 1) */
void keyboard_isr(void);

void get_keyboard_buffer(char *buf);

void keyboard_state_activate(void);