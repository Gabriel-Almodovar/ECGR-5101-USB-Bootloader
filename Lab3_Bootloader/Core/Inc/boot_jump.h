#ifndef BOOT_JUMP_H
#define BOOT_JUMP_H

#include <stdbool.h>

#define APPLICATION_ADDRESS      (0x08010000UL)
#define APPLICATION_FLASH_END    (0x08100000UL)

bool Boot_IsApplicationValid(void);
void Boot_PrepareForApplicationJump(void);
void Boot_JumpToApplication(void);

#endif /* BOOT_JUMP_H */
