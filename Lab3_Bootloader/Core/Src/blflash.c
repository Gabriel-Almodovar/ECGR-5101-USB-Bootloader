#include "blflash.h"
#include "stm32l4xx.h"
#include "stm32l4xx_hal_def.h"
#include "stm32l4xx_hal_flash.h"
#include "stm32l4xx_hal_flash_ex.h"
#include "stm32l4xx_hal_flash_ramfunc.h"
#include <sys/cdefs.h>

int erase_app_flash(uint32_t length) {
    if (length > APP_FLASH_LEN) {
        return 1;
    }
    return erase_flash((uint8_t*)APP_FLASH_START, length);
}

int erase_flash(uint8_t *start_addr, uint32_t length) {
    uint32_t rounded_length = (length % FLASH_PAGE_SIZE == 0) ? length : (length + (FLASH_PAGE_SIZE - (length % FLASH_PAGE_SIZE)));
    uint32_t end_page = ((uint32_t)start_addr - FLASH_BASE + rounded_length) / FLASH_PAGE_SIZE;
    uint32_t pages_per_bank = FLASH_BANK_SIZE / FLASH_PAGE_SIZE;
    uint32_t bank1_end = (end_page < pages_per_bank) ? end_page : pages_per_bank;
    uint32_t bank2_pages = (end_page < pages_per_bank) ? 0 : (end_page - pages_per_bank);
    uint32_t first_page = ((uint32_t)start_addr - FLASH_BASE) / FLASH_PAGE_SIZE + 1;
    uint32_t bank1_pages = bank1_end - first_page;

    __disable_irq();
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_ALL_ERRORS);

    FLASH_EraseInitTypeDef eraseInitStruct = {0};
    uint32_t pageError = 0;

    eraseInitStruct.TypeErase = FLASH_TYPEERASE_PAGES;
    eraseInitStruct.Banks = FLASH_BANK_1;
    eraseInitStruct.Page = first_page;
    eraseInitStruct.NbPages = bank1_pages;

    HAL_StatusTypeDef status = HAL_FLASHEx_Erase(&eraseInitStruct, &pageError);

    if (status != HAL_OK) {
        HAL_FLASH_Lock();
        __enable_irq();
        return 1;
    }

    
    if (bank2_pages > 0) {
        eraseInitStruct.TypeErase = FLASH_TYPEERASE_PAGES;
        eraseInitStruct.Banks = FLASH_BANK_2;
        eraseInitStruct.Page = 0;
        eraseInitStruct.NbPages = bank2_pages;

        HAL_StatusTypeDef status = HAL_FLASHEx_Erase(&eraseInitStruct, &pageError);

        if (status != HAL_OK) {
            HAL_FLASH_Lock();
            __enable_irq();
            return 1;
        }
    }

    HAL_FLASH_Lock();
    __enable_irq();

    return 0;
}

__RAM_FUNC int write_flash(uint8_t *start_addr, uint8_t *source, uint32_t length) {
    HAL_FLASH_Unlock();

    for (uint32_t i = 0; i < length; i += 8) {
        HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD, (uint32_t)start_addr + i, *(uint32_t*)(source + i));
    }

    HAL_FLASH_Lock();

    return 0;
}