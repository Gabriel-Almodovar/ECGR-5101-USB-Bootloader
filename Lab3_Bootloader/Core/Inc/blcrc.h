#ifndef BLCRC_H
#define BLCRC_H

#include <stdint.h>

/*
 * CRC-32 (IEEE 802.3), the same CRC that Python's zlib.crc32() computes:
 *   polynomial 0x04C11DB7 (bit-reversed form 0xEDB88320), initial value
 *   0xFFFFFFFF, input and output reflected, final XOR 0xFFFFFFFF.
 *
 * Check value: crc32("123456789") == 0xCBF43926.
 */
uint32_t crc32_compute(const uint8_t *data, uint32_t len);

#endif // BLCRC_H
