// SPDX-License-Identifier: BSD-2-Clause-Patent
// MediaTek MT8168 MSDC0 (eMMC) & MSDC1 (microSD) platform hooks for MsdcDxe.
// Verified against amazon-onyx TRM Vol. 2 & Vol. 3.

#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/DebugLib.h>
#include <Library/MsdcImplLib.h>

#include <Protocol/MtkGpio.h>
#include <Protocol/MtkClock.h>
#include <Protocol/MtkPmic.h>

MSDC_PLATFORM_INFO gPlatformInfo = {
  .NumberOfHosts  = 2,
  .UseTop         = TRUE,
  .MsdcPadTuneReg = 0xF0,
  .TuningStep     = { 32, 32 },
  .AsyncFifo      = TRUE,
  .BusyCheck      = TRUE,
  .StopClkFix     = TRUE,
  .EnhanceRx      = TRUE,
};

STATIC MTK_GPIO_PROTOCOL  *mGpio  = NULL;
STATIC MTK_CLOCK_PROTOCOL *mClock = NULL;
STATIC MTK_PMIC_PROTOCOL  *mPmic  = NULL;

STATIC
VOID
EnableClockByName (
  IN CONST CHAR8 *Name,
  IN BOOLEAN      Enable)
{
  EFI_STATUS Status;
  UINT32     ClockId;

  Status = mClock->GetId (Name, &ClockId);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "MT8168 MsdcImpl: GetId(%a) failed: %r\n", Name, Status));
    return;
  }

  Status = mClock->SetEnable (ClockId, Enable);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "MT8168 MsdcImpl: SetEnable(%a, %d) failed: %r\n", Name, Enable, Status));
  }
}

VOID
GetSourceClockRate (
  UINT32 Index,
  UINTN *Hz)
{
  EFI_STATUS Status;
  UINT32     ClockId;

  Status = mClock->GetId (Index == 0 ? "TOP_MSDC50_0" : "TOP_MSDC30_1", &ClockId);
  if (EFI_ERROR (Status)) {
    *Hz = (Index == 0) ? 400000000U : 200000000U;
    return;
  }

  Status = mClock->GetFrequency (ClockId, Hz);
  if (EFI_ERROR (Status) || (*Hz == 0)) {
    *Hz = (Index == 0) ? 400000000U : 200000000U;
  }
}

VOID
SourceClockControl (
  UINT32  Index,
  BOOLEAN Enable)
{
  if (Index == 0) {
    EnableClockByName ("INFRA_MSDC0_SRC", Enable);
    EnableClockByName ("INFRA_AP_MSDC0", Enable);
  } else {
    EnableClockByName ("INFRA_MSDC1_SRC", Enable);
  }
}

VOID
ClockControl (
  UINT32  Index,
  BOOLEAN Enable)
{
  if (Index == 0) {
    EnableClockByName ("TOP_MSDC50_0", Enable);
    EnableClockByName ("INFRA_MSDC0", Enable);
    EnableClockByName ("INFRA_MSDC0_SF", Enable);
  } else {
    EnableClockByName ("TOP_MSDC30_1", Enable);
    EnableClockByName ("INFRA_MSDC1", Enable);
    EnableClockByName ("INFRA_MSDC1_SF", Enable);
  }
}

VOID
PowerControl (
  UINT32  Index,
  BOOLEAN Enable)
{
  if (Index == 0 && FixedPcdGetBool (PcdStorageIsEMMC)) {
    mPmic->RegulatorSetEnable ("ldo_vemc", Enable);
  } else {
    mPmic->RegulatorSetEnable ("ldo_vmch", Enable);
    mPmic->RegulatorSetEnable ("ldo_vmc", Enable);
  }
}

VOID
InitGpio (
  UINT32 Index)
{
  if (Index == 0 && FixedPcdGetBool (PcdStorageIsEMMC)) {
    // MT8168 MSDC0 (eMMC) pins: GPIO 93..104 -> Func1
    mGpio->SetMode (93,  1); // MSDC0_DAT7
    mGpio->SetMode (94,  1); // MSDC0_DAT6
    mGpio->SetMode (95,  1); // MSDC0_DAT5
    mGpio->SetMode (96,  1); // MSDC0_DAT4
    mGpio->SetMode (97,  1); // MSDC0_RSTB
    mGpio->SetMode (98,  1); // MSDC0_CMD
    mGpio->SetMode (99,  1); // MSDC0_CLK
    mGpio->SetMode (100, 1); // MSDC0_DAT3
    mGpio->SetMode (101, 1); // MSDC0_DAT2
    mGpio->SetMode (102, 1); // MSDC0_DAT1
    mGpio->SetMode (103, 1); // MSDC0_DAT0
    mGpio->SetMode (104, 1); // MSDC0_DSL
  } else {
    // MT8168 MSDC1 (microSD) pins: GPIO 87..92 -> Func1
    mGpio->SetMode (87, 1); // MSDC1_CMD
    mGpio->SetMode (88, 1); // MSDC1_CLK
    mGpio->SetMode (89, 1); // MSDC1_DAT0
    mGpio->SetMode (90, 1); // MSDC1_DAT1
    mGpio->SetMode (91, 1); // MSDC1_DAT2
    mGpio->SetMode (92, 1); // MSDC1_DAT3
  }
}

EFI_STATUS
EFIAPI
MsdcLibConstructor (
  VOID)
{
  EFI_STATUS Status;

  Status = gBS->LocateProtocol (&gMediaTekGpioProtocolGuid, NULL, (VOID **)&mGpio);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "MT8168 MsdcImpl: Locate GPIO failed: %r\n", Status));
    ASSERT_EFI_ERROR (Status);
  }

  Status = gBS->LocateProtocol (&gMediaTekClockProtocolGuid, NULL, (VOID **)&mClock);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "MT8168 MsdcImpl: Locate Clock failed: %r\n", Status));
    ASSERT_EFI_ERROR (Status);
  }

  Status = gBS->LocateProtocol (&gMediaTekPmicProtocolGuid, NULL, (VOID **)&mPmic);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "MT8168 MsdcImpl: Locate PMIC failed: %r\n", Status));
    ASSERT_EFI_ERROR (Status);
  }

  // Configure microSD LDOs to 3.3V (safe default for SD identification)
  (VOID)mPmic->RegulatorSetVoltage ("ldo_vmch", 3300000);
  (VOID)mPmic->RegulatorSetVoltage ("ldo_vmc", 3300000);

  return EFI_SUCCESS;
}
