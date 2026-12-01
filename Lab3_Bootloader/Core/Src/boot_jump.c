#include "boot_jump.h"

#include "stm32l4xx_hal.h"

#define SRAM1_START_ADDRESS      (0x20000000UL)
#define SRAM1_END_ADDRESS        (0x20040000UL)
#define NVIC_REGISTER_BANK_COUNT (8UL)

typedef void (*ApplicationEntryPoint)(void);

static uint32_t Boot_ReadApplicationWord(uint32_t offset)
{
  return *(const volatile uint32_t *)(APPLICATION_ADDRESS + offset);
}

bool Boot_IsApplicationValid(void)
{
  const uint32_t initialMsp = Boot_ReadApplicationWord(0U);
  const uint32_t resetHandler = Boot_ReadApplicationWord(4U);
  const uint32_t resetHandlerAddress = resetHandler & ~1UL;

  const bool validMsp = ((initialMsp & 0x7UL) == 0U) &&
                        (initialMsp >= SRAM1_START_ADDRESS) &&
                        (initialMsp <= SRAM1_END_ADDRESS);
  const bool validResetHandler = ((resetHandler & 1UL) != 0U) &&
                                 (resetHandlerAddress >= APPLICATION_ADDRESS) &&
                                 (resetHandlerAddress < APPLICATION_FLASH_END);

  return validMsp && validResetHandler;
}

void Boot_PrepareForApplicationJump(void)
{
  uint32_t registerBank;

  __disable_irq();

  SysTick->CTRL = 0U;
  SysTick->LOAD = 0U;
  SysTick->VAL = 0U;

  for (registerBank = 0U; registerBank < NVIC_REGISTER_BANK_COUNT; registerBank++)
  {
    NVIC->ICER[registerBank] = 0xFFFFFFFFUL;
    NVIC->ICPR[registerBank] = 0xFFFFFFFFUL;
  }
}

void Boot_JumpToApplication(void)
{
  const uint32_t initialMsp = Boot_ReadApplicationWord(0U);
  const uint32_t resetHandler = Boot_ReadApplicationWord(4U);
  const ApplicationEntryPoint applicationEntry = (ApplicationEntryPoint)resetHandler;

  SCB->VTOR = APPLICATION_ADDRESS;
  __DSB();
  __ISB();

  __set_MSP(initialMsp);
  __set_CONTROL(0U);
  __ISB();

  __enable_irq();
  applicationEntry();

  while (1)
  {
  }
}
