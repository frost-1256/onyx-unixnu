// SPDX-License-Identifier: BSD-2-Clause-Patent
// Early SEC initialization for MediaTek MT8168 (amazon-onyx).

#include <Library/IoLib.h>
#include <Library/MemoryMapHelperLib.h>
#include <Library/PlatformSecLib.h>

#include "PlatformRegisters.h"

VOID
DisableWatchDogTimer (
  VOID)
{
  // Stop TOPRGU immediately: U-Boot / LK leave a 60s watchdog armed.
  MmioWrite32 (WDT_BASE, WDT_MODE_KEY);
}

VOID
ConfigureOvlForSimpleFb (
  VOID)
{
  EFI_STATUS                   Status;
  EFI_MEMORY_REGION_DESCRIPTOR OvlRegion;

  Status = LocateMemoryRegionByName ("Display OVL", &OvlRegion);
  if (EFI_ERROR (Status)) {
    return;
  }

  // Enable constant blending on Layer 0 so GOP blts are always visible even if
  // alpha bits are 0, and disable LK's Layer 3 mode-text overlay if active.
  MmioOr32 (OvlRegion.Address + OVL_PITCH_OFFSET (0), OVL_CONST_BLEND);
  MmioAnd32 (OvlRegion.Address + OVL_SRC_CON, ~(UINT32)BIT3);
}

VOID
PlatformInitialize (
  VOID)
{
  DisableWatchDogTimer ();
  ConfigureOvlForSimpleFb ();
}
