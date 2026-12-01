#include "blcrc.h"

#define CRC32_POLY_REFLECTED 0xEDB88320u

/*
 * Bit-by-bit CRC-32. Each input byte is XORed into the low byte of the
 * running CRC, then the CRC is shifted right 8 times; whenever the bit that
 * falls off is 1, the polynomial is XORed back in. This is slower than a
 * 256-entry lookup table, but uses no flash for a table and is fast enough
 * here: a 64 KB image takes only a few milliseconds at 80 MHz.
 */
uint32_t crc32_compute(const uint8_t *data, uint32_t len) {
    uint32_t crc = 0xFFFFFFFFu;

    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++) {
            if (crc & 1u) {
                crc = (crc >> 1) ^ CRC32_POLY_REFLECTED;
            } else {
                crc >>= 1;
            }
        }
    }

    return crc ^ 0xFFFFFFFFu;
}
