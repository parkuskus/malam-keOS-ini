#ifndef _PORTIO_H
#define _PORTIO_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/**
 * out:
 *   Kirim 8-bit data ke I/O port.
 * @param port Port tujuan (DX)
 * @param data Byte data (AL)
 */
void out(uint16_t port, uint8_t data);

/**
 * in:
 *   Baca 8-bit data dari I/O port.
 * @param port Port sumber (DX)
 * @return Byte yang dibaca (AL)
 */
uint8_t in(uint16_t port);

/* ========= Tambahan untuk disk (ATA PIO butuh 16-bit) ========= */

/**
 * out16:
 *   Kirim 16-bit data (word) ke I/O port.
 *   Dipakai untuk tulis data sektor ke ATA DATA register (0x1F0).
 */
void out16(uint16_t port, uint16_t data);

/**
 * in16:
 *   Baca 16-bit data (word) dari I/O port.
 *   Dipakai untuk baca data sektor dari ATA DATA register (0x1F0).
 */
uint16_t in16(uint16_t port);

#endif /* _PORTIO_H */
