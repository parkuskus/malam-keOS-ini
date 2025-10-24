#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/cpu/portio.h"

/* ===== 8-bit port I/O ===== */

void out(uint16_t port, uint8_t data) {
    __asm__ volatile ("outb %0, %1" : : "a"(data), "Nd"(port));
}

uint8_t in(uint16_t port) {
    uint8_t ret;
    __asm__ volatile ("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

/* ===== 16-bit port I/O (untuk ATA PIO) ===== */

void out16(uint16_t port, uint16_t data) {
    __asm__ volatile ("outw %0, %1" : : "a"(data), "Nd"(port));
}

uint16_t in16(uint16_t port) {
    uint16_t ret;
    __asm__ volatile ("inw %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}
