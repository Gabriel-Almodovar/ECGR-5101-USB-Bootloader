// Prints crc32_compute() of stdin as 8 hex digits (built by tests/test_crc.py)
#include <stdio.h>
#include <stdlib.h>
#include "blcrc.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

int main(void) {
#ifdef _WIN32
    // Windows opens stdin/stdout in text mode, which alters raw bytes
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    static uint8_t data[1 << 20];
    size_t n = fread(data, 1, sizeof(data), stdin);
    printf("%08lX\n", (unsigned long)crc32_compute(data, (uint32_t)n));
    return 0;
}
