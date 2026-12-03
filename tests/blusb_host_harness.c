/*
 * PC test harness for blusb.c and blcrc.c (built by tests/test_crc.py).
 * Reads frames from stdin as [u16 little-endian length][frame bytes], passes
 * each to process_usb_frame() as if it came from CDC_Receive_FS(), and
 * writes every reply packet to stdout. At end of input it writes the final
 * update_state (1 byte), the u32 image length, then that many flash bytes.
 */
#include <stdio.h>
#include <string.h>
#include "blusb.h"
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#include "blflash.h"

uint8_t fake_flash[APP_FLASH_LEN];
static uint32_t erased_len;

int erase_app_flash(uint32_t length) {
    if (length > APP_FLASH_LEN) {
        return 1;
    }
    memset(fake_flash, 0xFF, APP_FLASH_LEN);
    erased_len = length;
    return 0;
}

// Like real flash: programs whole 8-byte double words, and can only clear bits
int write_flash(uint8_t *start_addr, uint8_t *source, uint32_t length) {
    for (uint32_t i = 0; i < length; i += 8) {
        uint32_t remaining = length - i;
        if (remaining > 8) {
            remaining = 8;
        }
        for (int b = 0; b < 8; b++) {
            uint8_t value = (b < (int)remaining) ? source[i + b] : 0xFF;
            start_addr[i + b] &= value;
        }
    }
    return 0;
}

uint8_t CDC_Transmit_FS(uint8_t *Buf, uint16_t Len) {
    fwrite(Buf, 1, Len, stdout);
    return 0;
}

int main(void) {
#ifdef _WIN32
    // Windows opens stdin/stdout in text mode, which alters raw bytes
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    uint8_t frame[USB_BUF_SIZE];
    uint8_t lenbuf[2];
    while (fread(lenbuf, 1, 2, stdin) == 2) {
        uint16_t len = (uint16_t)(lenbuf[0] | (lenbuf[1] << 8));
        if (len > sizeof(frame) || fread(frame, 1, len, stdin) != len) {
            return 2;
        }
        process_usb_frame(frame, len);
    }
    uint8_t state = (uint8_t)update_state;
    fwrite(&state, 1, 1, stdout);
    fwrite(&erased_len, 4, 1, stdout);
    fwrite(fake_flash, 1, erased_len, stdout);
    return 0;
}
