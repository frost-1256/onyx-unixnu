// SPDX-License-Identifier: BSD-2-Clause-Patent
// MediaTek MT6357 PMIC DXE driver (for MT8168 / amazon-onyx).
// Register addresses verified against MT6357 datasheet & live amazon-onyx TRM.

#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>

#include <Protocol/MtkPmicWrapper.h>
#include <Protocol/MtkPmic.h>

#define MT6357_TOPSTATUS        0x0024
#define MT6357_PWRKEY_MASK      BIT1
#define MT6357_HOMEKEY_MASK     BIT3

#define MT6357_CON0_ENABLE_MASK BIT0

typedef enum {
  Ldo,
  FixedLdo,
  Buck
} MTK_REGULATOR_TYPE;

typedef struct {
  UINT32 Voltage;
  UINT8  Mask;
} MTK_VOSEL;

typedef struct {
  UINT16           Con0Reg;
  UINT16           AnaReg;
  UINT16           VoselShift;
  UINT16           VoselMask;
  CONST MTK_VOSEL *Ranges;
  UINT16           RangesLen;
} MTK_LDO_DESC;

typedef struct {
  UINT16 Con0Reg;
  UINT32 Voltage;
} MTK_FIXED_LDO_DESC;

typedef struct {
  UINT16 Con0Reg;
  UINT16 VSelReg;
  UINT16 VSelMask;
  UINT32 Step;
  UINT32 Min;
  UINT32 Max;
} MTK_BUCK_DESC;

typedef struct {
  CONST CHAR8        *Name;
  MTK_REGULATOR_TYPE  Type;
  union {
    MTK_LDO_DESC       Ldo;
    MTK_FIXED_LDO_DESC FixedLdo;
    MTK_BUCK_DESC      Buck;
  };
} MTK_REGULATOR_DESC;

STATIC CONST MTK_VOSEL mVmchVemcRanges[] = {
  { 2900000, 0x2 },
  { 3000000, 0x3 },
  { 3300000, 0x5 },
};

STATIC CONST MTK_VOSEL mVmcRanges[] = {
  { 1800000, 0x4 },
  { 2900000, 0xA },
  { 3000000, 0xB },
  { 3300000, 0xD },
};

STATIC CONST MTK_VOSEL mVusbRanges[] = {
  { 3000000, 0x3 },
  { 3100000, 0x4 },
};

STATIC CONST MTK_VOSEL mVefuseRanges[] = {
  { 1700000, 0xB },
  { 1800000, 0xC },
  { 1900000, 0xD },
};

STATIC CONST MTK_VOSEL mVldo28Ranges[] = {
  { 2800000, 0x1 },
  { 3000000, 0x3 },
};

STATIC CONST MTK_VOSEL mVcn33Ranges[] = {
  { 3300000, 0x1 },
  { 3400000, 0x2 },
  { 3500000, 0x3 },
};

STATIC CONST MTK_REGULATOR_DESC mRegulators[] = {
  // Bucks (linear 518750 + step * 6250 uV for VPROC / VCORE)
  {
    .Name = "buck_vproc",
    .Type = Buck,
    .Buck = {
      .Con0Reg  = 0x1488,
      .VSelReg  = 0x14AA,
      .VSelMask = 0x7F,
      .Step     = 6250,
      .Min      = 518750,
      .Max      = 1312500,
    },
  },
  {
    .Name = "buck_vcore",
    .Type = Buck,
    .Buck = {
      .Con0Reg  = 0x1508,
      .VSelReg  = 0x152A,
      .VSelMask = 0x7F,
      .Step     = 6250,
      .Min      = 518750,
      .Max      = 1312500,
    },
  },
  {
    .Name = "buck_vmodem",
    .Type = Buck,
    .Buck = {
      .Con0Reg  = 0x1588,
      .VSelReg  = 0x15AA,
      .VSelMask = 0x7F,
      .Step     = 6250,
      .Min      = 500000,
      .Max      = 1293750,
    },
  },
  {
    .Name = "buck_vs1",
    .Type = Buck,
    .Buck = {
      .Con0Reg  = 0x1608,
      .VSelReg  = 0x1632,
      .VSelMask = 0x7F,
      .Step     = 12500,
      .Min      = 1200000,
      .Max      = 2787500,
    },
  },
  {
    .Name = "buck_vpa",
    .Type = Buck,
    .Buck = {
      .Con0Reg  = 0x1688,
      .VSelReg  = 0x168A,
      .VSelMask = 0x3F,
      .Step     = 50000,
      .Min      = 500000,
      .Max      = 3650000,
    },
  },
  // Linear LDOs (VSRAM_PROC / VSRAM_OTHERS: write VSEL mask is 0x007F!)
  {
    .Name = "ldo_vsram_proc",
    .Type = Buck,
    .Buck = {
      .Con0Reg  = 0x19B2,
      .VSelReg  = 0x19FA,
      .VSelMask = 0x7F,
      .Step     = 6250,
      .Min      = 518750,
      .Max      = 1312500,
    },
  },
  {
    .Name = "ldo_vsram_others",
    .Type = Buck,
    .Buck = {
      .Con0Reg  = 0x19D0,
      .VSelReg  = 0x19FC,
      .VSelMask = 0x7F,
      .Step     = 6250,
      .Min      = 518750,
      .Max      = 1312500,
    },
  },
  // Configurable LDOs
  {
    .Name = "ldo_vemc",
    .Type = Ldo,
    .Ldo  = {
      .Con0Reg    = 0x1988,
      .AnaReg     = 0x1C20,
      .VoselShift = 8,
      .VoselMask  = 0x7,
      .Ranges     = mVmchVemcRanges,
      .RangesLen  = ARRAY_SIZE (mVmchVemcRanges),
    },
  },
  {
    .Name = "ldo_vmch",
    .Type = Ldo,
    .Ldo  = {
      .Con0Reg    = 0x1AC4,
      .AnaReg     = 0x1C38,
      .VoselShift = 8,
      .VoselMask  = 0x7,
      .Ranges     = mVmchVemcRanges,
      .RangesLen  = ARRAY_SIZE (mVmchVemcRanges),
    },
  },
  {
    .Name = "ldo_vmc",
    .Type = Ldo,
    .Ldo  = {
      .Con0Reg    = 0x1AB0,
      .AnaReg     = 0x1C3C,
      .VoselShift = 8,
      .VoselMask  = 0xF,
      .Ranges     = mVmcRanges,
      .RangesLen  = ARRAY_SIZE (mVmcRanges),
    },
  },
  {
    .Name = "ldo_vusb33",
    .Type = Ldo,
    .Ldo  = {
      .Con0Reg    = 0x199C,
      .AnaReg     = 0x1C88,
      .VoselShift = 8,
      .VoselMask  = 0x7,
      .Ranges     = mVusbRanges,
      .RangesLen  = ARRAY_SIZE (mVusbRanges),
    },
  },
  {
    .Name = "ldo_vefuse",
    .Type = Ldo,
    .Ldo  = {
      .Con0Reg    = 0x1A44,
      .AnaReg     = 0x1C90,
      .VoselShift = 8,
      .VoselMask  = 0xF,
      .Ranges     = mVefuseRanges,
      .RangesLen  = ARRAY_SIZE (mVefuseRanges),
    },
  },
  {
    .Name = "ldo_vldo28",
    .Type = Ldo,
    .Ldo  = {
      .Con0Reg    = 0x1B32,
      .AnaReg     = 0x1C24,
      .VoselShift = 8,
      .VoselMask  = 0x3,
      .Ranges     = mVldo28Ranges,
      .RangesLen  = ARRAY_SIZE (mVldo28Ranges),
    },
  },
  {
    .Name = "ldo_vcn33_wifi",
    .Type = Ldo,
    .Ldo  = {
      .Con0Reg    = 0x1B2A,
      .AnaReg     = 0x1C1C,
      .VoselShift = 8,
      .VoselMask  = 0x3,
      .Ranges     = mVcn33Ranges,
      .RangesLen  = ARRAY_SIZE (mVcn33Ranges),
    },
  },
  // Fixed LDOs
  { .Name = "ldo_vaux18",   .Type = FixedLdo, .FixedLdo = { .Con0Reg = 0x191C, .Voltage = 1800000 } },
  { .Name = "ldo_vaud28",   .Type = FixedLdo, .FixedLdo = { .Con0Reg = 0x1930, .Voltage = 2800000 } },
  { .Name = "ldo_vio28",    .Type = FixedLdo, .FixedLdo = { .Con0Reg = 0x1944, .Voltage = 2800000 } },
  { .Name = "ldo_vio18",    .Type = FixedLdo, .FixedLdo = { .Con0Reg = 0x1958, .Voltage = 1800000 } },
  { .Name = "ldo_vcn18",    .Type = FixedLdo, .FixedLdo = { .Con0Reg = 0x1A58, .Voltage = 1800000 } },
  { .Name = "ldo_vcamio18", .Type = FixedLdo, .FixedLdo = { .Con0Reg = 0x1A9C, .Voltage = 1800000 } },
  { .Name = "ldo_vcn28",    .Type = FixedLdo, .FixedLdo = { .Con0Reg = 0x1B88, .Voltage = 2800000 } },
};

STATIC MTK_PMIC_WRAPPER_PROTOCOL *mPmicWrapper = NULL;

STATIC
CONST MTK_REGULATOR_DESC *
GetRegulatorByName (
  IN CONST CHAR8 *Name)
{
  if (Name == NULL) {
    return NULL;
  }

  for (UINTN Index = 0; Index < ARRAY_SIZE (mRegulators); Index++) {
    if (AsciiStrCmp (mRegulators[Index].Name, Name) == 0) {
      return &mRegulators[Index];
    }
  }

  return NULL;
}

VOID
PowerButtonPressed (
  OUT BOOLEAN *Pressed)
{
  UINT16 Value = 0xFFFF;

  mPmicWrapper->Read (MT6357_TOPSTATUS, &Value);
  *Pressed = ((Value & MT6357_PWRKEY_MASK) == 0) ? TRUE : FALSE;
}

VOID
HomeButtonPressed (
  OUT BOOLEAN *Pressed)
{
  UINT16 Value = 0xFFFF;

  mPmicWrapper->Read (MT6357_TOPSTATUS, &Value);
  *Pressed = ((Value & MT6357_HOMEKEY_MASK) == 0) ? TRUE : FALSE;
}

EFI_STATUS
RegulatorSetEnable (
  IN CONST CHAR8 *Name,
  IN BOOLEAN      Enable)
{
  UINT16 Value;
  UINT16 Con0Reg;
  CONST MTK_REGULATOR_DESC *Regulator = GetRegulatorByName (Name);

  if (Regulator == NULL) {
    DEBUG ((EFI_D_ERROR, "MT6357: Invalid regulator name \"%a\"\n", Name));
    return EFI_INVALID_PARAMETER;
  }

  switch (Regulator->Type) {
    case Ldo:      Con0Reg = Regulator->Ldo.Con0Reg;      break;
    case FixedLdo: Con0Reg = Regulator->FixedLdo.Con0Reg; break;
    case Buck:     Con0Reg = Regulator->Buck.Con0Reg;     break;
    default:       return EFI_INVALID_PARAMETER;
  }

  mPmicWrapper->Read (Con0Reg, &Value);
  if (Enable) {
    Value |= MT6357_CON0_ENABLE_MASK;
  } else {
    Value &= ~MT6357_CON0_ENABLE_MASK;
  }
  mPmicWrapper->Write (Con0Reg, Value);
  return EFI_SUCCESS;
}

EFI_STATUS
RegulatorIsEnabled (
  IN  CONST CHAR8 *Name,
  OUT BOOLEAN     *Enabled)
{
  UINT16 Value;
  UINT16 Con0Reg;
  CONST MTK_REGULATOR_DESC *Regulator = GetRegulatorByName (Name);

  if (Regulator == NULL || Enabled == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  switch (Regulator->Type) {
    case Ldo:      Con0Reg = Regulator->Ldo.Con0Reg;      break;
    case FixedLdo: Con0Reg = Regulator->FixedLdo.Con0Reg; break;
    case Buck:     Con0Reg = Regulator->Buck.Con0Reg;     break;
    default:       return EFI_INVALID_PARAMETER;
  }

  mPmicWrapper->Read (Con0Reg, &Value);
  *Enabled = ((Value & MT6357_CON0_ENABLE_MASK) != 0) ? TRUE : FALSE;
  return EFI_SUCCESS;
}

EFI_STATUS
RegulatorSetVoltage (
  IN CONST CHAR8 *Name,
  IN UINT32       Voltage)
{
  UINT16 Value;
  CONST MTK_REGULATOR_DESC *Regulator = GetRegulatorByName (Name);

  if (Regulator == NULL) {
    DEBUG ((EFI_D_ERROR, "MT6357: Invalid regulator name \"%a\"\n", Name));
    return EFI_INVALID_PARAMETER;
  }

  switch (Regulator->Type) {
    case Ldo:
    {
      UINTN Index;
      UINT8 Vosel = 0;

      for (Index = 0; Index < Regulator->Ldo.RangesLen; Index++) {
        if (Voltage == Regulator->Ldo.Ranges[Index].Voltage) {
          Vosel = Regulator->Ldo.Ranges[Index].Mask;
          break;
        }
      }

      if (Index == Regulator->Ldo.RangesLen) {
        return EFI_INVALID_PARAMETER;
      }

      mPmicWrapper->Read (Regulator->Ldo.AnaReg, &Value);
      Value &= ~(Regulator->Ldo.VoselMask << Regulator->Ldo.VoselShift);
      Value |= ((UINT16)(Vosel & Regulator->Ldo.VoselMask)) << Regulator->Ldo.VoselShift;
      mPmicWrapper->Write (Regulator->Ldo.AnaReg, Value);
      return EFI_SUCCESS;
    }

    case FixedLdo:
      return EFI_UNSUPPORTED;

    case Buck:
      if (Voltage > Regulator->Buck.Max) {
        Voltage = Regulator->Buck.Max;
      } else if (Voltage < Regulator->Buck.Min) {
        Voltage = Regulator->Buck.Min;
      }

      mPmicWrapper->Read (Regulator->Buck.VSelReg, &Value);
      Value &= ~Regulator->Buck.VSelMask;
      Value |= ((Voltage - Regulator->Buck.Min) / Regulator->Buck.Step) & Regulator->Buck.VSelMask;
      mPmicWrapper->Write (Regulator->Buck.VSelReg, Value);
      return EFI_SUCCESS;

    default:
      return EFI_INVALID_PARAMETER;
  }
}

EFI_STATUS
RegulatorGetVoltage (
  IN  CONST CHAR8 *Name,
  OUT UINT32      *Voltage)
{
  UINT16 Value;
  CONST MTK_REGULATOR_DESC *Regulator = GetRegulatorByName (Name);

  if (Regulator == NULL || Voltage == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  switch (Regulator->Type) {
    case Ldo:
      mPmicWrapper->Read (Regulator->Ldo.AnaReg, &Value);
      Value = (Value >> Regulator->Ldo.VoselShift) & Regulator->Ldo.VoselMask;
      for (UINTN Index = 0; Index < Regulator->Ldo.RangesLen; Index++) {
        if (Value == Regulator->Ldo.Ranges[Index].Mask) {
          *Voltage = Regulator->Ldo.Ranges[Index].Voltage;
          return EFI_SUCCESS;
        }
      }
      return EFI_DEVICE_ERROR;

    case FixedLdo:
      *Voltage = Regulator->FixedLdo.Voltage;
      return EFI_SUCCESS;

    case Buck:
      mPmicWrapper->Read (Regulator->Buck.VSelReg, &Value);
      Value &= Regulator->Buck.VSelMask;
      *Voltage = Regulator->Buck.Min + (Value * Regulator->Buck.Step);
      return EFI_SUCCESS;

    default:
      return EFI_INVALID_PARAMETER;
  }
}

STATIC MTK_PMIC_PROTOCOL mPmic = {
  PowerButtonPressed,
  HomeButtonPressed,
  RegulatorSetEnable,
  RegulatorIsEnabled,
  RegulatorSetVoltage,
  RegulatorGetVoltage
};

EFI_STATUS
EFIAPI
InitPmic (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_STATUS Status;

  Status = gBS->LocateProtocol (&gMediaTekPmicWrapperProtocolGuid, NULL, (VOID **)&mPmicWrapper);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "MT6357: Failed to locate PMIC Wrapper protocol: %r\n", Status));
    return Status;
  }

  Status = gBS->InstallMultipleProtocolInterfaces (&ImageHandle, &gMediaTekPmicProtocolGuid, &mPmic, NULL);
  if (EFI_ERROR (Status)) {
    DEBUG ((EFI_D_ERROR, "MT6357: Failed to register PMIC protocol: %r\n", Status));
    return Status;
  }

  return EFI_SUCCESS;
}
