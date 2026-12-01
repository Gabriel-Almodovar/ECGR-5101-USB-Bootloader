#include "boot_launch_policy.h"

#include "stm32l4xx_hal.h"

static uint32_t launchWindowStartMs;
static bool updateInProgress;

void Boot_LaunchPolicy_Start(void)
{
  updateInProgress = false;
  Boot_LaunchPolicy_ResetTimeout();
}

void Boot_LaunchPolicy_ResetTimeout(void)
{
  launchWindowStartMs = HAL_GetTick();
}

void Boot_LaunchPolicy_SetUpdateInProgress(bool isUpdateInProgress)
{
  if (updateInProgress && !isUpdateInProgress)
  {
    Boot_LaunchPolicy_ResetTimeout();
  }

  updateInProgress = isUpdateInProgress;
}

bool Boot_LaunchPolicy_ShouldLaunch(bool applicationIsValid, bool userButtonPressed)
{
  const bool timeoutElapsed =
      (uint32_t)(HAL_GetTick() - launchWindowStartMs) >= BOOT_AUTO_LAUNCH_DELAY_MS;

  return applicationIsValid && !updateInProgress &&
         (userButtonPressed || timeoutElapsed);
}
