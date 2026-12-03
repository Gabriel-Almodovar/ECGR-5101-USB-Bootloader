#include "blflash.h"
#include "stm32l4xx.h"
#include "stm32l4xx_hal_def.h"
#include "stm32l4xx_hal_flash.h"
#include "stm32l4xx_hal_flash_ex.h"
#include "stm32l4xx_hal_flash_ramfunc.h"
#include <stddef.h>

int erase_app_flash(uint32_t length) {
    if ((length == 0U) || (length > APP_FLASH_LEN)) {
        return 1;
    }
    return erase_flash((uint8_t*)APP_FLASH_START, length);
}

int erase_flash(uint8_t *start_addr, uint32_t length) {
    const uint32_t flash_length = FLASH_BANK_SIZE * 2U;
    const uint32_t start = (uint32_t)(uintptr_t)start_addr;
    const uint32_t start_offset = (start >= FLASH_BASE) ? (start - FLASH_BASE) : flash_length;
    uint32_t rounded_length;
    uint32_t end_page;
    uint32_t pages_per_bank = FLASH_BANK_SIZE / FLASH_PAGE_SIZE;
    uint32_t bank1_end;
    uint32_t bank2_pages;
    uint32_t first_page;
    uint32_t bank1_pages;

    if ((start_addr == NULL) || (length == 0U) ||
        ((start_offset % FLASH_PAGE_SIZE) != 0U) ||
        (start_offset >= flash_length) ||
        (length > (flash_length - start_offset))) {
        return 1;
    }

    rounded_length = length + (FLASH_PAGE_SIZE - 1U);
    rounded_length -= rounded_length % FLASH_PAGE_SIZE;
    if (rounded_length > (flash_length - start_offset)) {
        return 1;
    }

    end_page = (start_offset + rounded_length) / FLASH_PAGE_SIZE;
    bank1_end = (end_page < pages_per_bank) ? end_page : pages_per_bank;
    bank2_pages = (end_page < pages_per_bank) ? 0U : (end_page - pages_per_bank);
    first_page = start_offset / FLASH_PAGE_SIZE;
    bank1_pages = (first_page < pages_per_bank) ? (bank1_end - first_page) : 0U;

    __disable_irq();
    if (HAL_FLASH_Unlock() != HAL_OK) {
        __enable_irq();
        return 1;
    }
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
        eraseInitStruct.Page = (first_page < pages_per_bank) ? 0U : (first_page - pages_per_bank);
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
    if ((start_addr == NULL) || (source == NULL) || ((uint32_t)(uintptr_t)start_addr % 8U) != 0U) {
        return 1;
    }

    if (HAL_FLASH_Unlock() != HAL_OK) {
        return 1;
    }

    for (uint32_t i = 0; i < length; i += 8) {
        uint64_t double_word = UINT64_MAX;
        uint32_t remaining = length - i;
        if (remaining > 8U) {
            remaining = 8U;
        }
        for (uint32_t byte = 0U; byte < remaining; byte++) {
            double_word &= ~(UINT64_C(0xFF) << (8U * byte));
            double_word |= ((uint64_t)source[i + byte]) << (8U * byte);
        }
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,
                              (uint32_t)(uintptr_t)start_addr + i,
                              double_word) != HAL_OK) {
            HAL_FLASH_Lock();
            return 1;
        }
    }

    HAL_FLASH_Lock();

    return 0;
}
