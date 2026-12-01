// PC-test stand-in for blflash.h: the "app flash" is a RAM array
#ifndef BLFLASH_H
#define BLFLASH_H
#include <stdint.h>
#define APP_FLASH_LEN (960 * 1024)
extern uint8_t fake_flash[APP_FLASH_LEN];
#define APP_FLASH_START ((uintptr_t)fake_flash)
int erase_app_flash(uint32_t length);
int write_flash(uint8_t *start_addr, uint8_t *source, uint32_t length);
#endif
