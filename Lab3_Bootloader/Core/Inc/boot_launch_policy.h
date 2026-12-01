#ifndef BOOT_LAUNCH_POLICY_H
#define BOOT_LAUNCH_POLICY_H

#include <stdbool.h>

#define BOOT_AUTO_LAUNCH_DELAY_MS (10000UL)

void Boot_LaunchPolicy_Start(void);
void Boot_LaunchPolicy_ResetTimeout(void);

/* Set true after accepting START. Set false only after the full image CRC passes. */
void Boot_LaunchPolicy_SetUpdateInProgress(bool updateInProgress);

/* Returns true only for a valid application while no update is in progress. */
bool Boot_LaunchPolicy_ShouldLaunch(bool applicationIsValid, bool userButtonPressed);

#endif /* BOOT_LAUNCH_POLICY_H */
