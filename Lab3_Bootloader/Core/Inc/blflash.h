#ifndef BLFLASH_H
#define BLFLASH_H

#include <stdint.h>

#define APP_FLASH_START 0x8010000
#define APP_FLASH_LEN (960 * 1024)

int erase_app_flash(uint32_t length);
int erase_flash(uint8_t *start_addr, uint32_t length);
int write_flash(uint8_t *start_addr, uint8_t *source, uint32_t length);

#endif // BLFLASH_H