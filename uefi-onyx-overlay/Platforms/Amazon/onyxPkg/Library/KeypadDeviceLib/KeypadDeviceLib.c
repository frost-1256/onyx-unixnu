// SPDX-License-Identifier: BSD-2-Clause-Patent
// Amazon Fire HD 8 (2020, onyx, MT8168 + MT6357) UEFI Keypad Driver.
// Verified against amazon-onyx TRM Vol. 2 & Vol. 3:
//   - Volume Up   (SCAN_UP)   : MT8168 Keypad 0x10010004 bit 0 (active-low)
//   - Volume Down (SCAN_DOWN) : MT6357 PMIC TOPSTATUS (0x0024) bit 3 HOMEKEY (active-low)
//   - Power       (ENTER/ESC) : MT6357 PMIC TOPSTATUS (0x0024) bit 1 PWRKEY (active-low)

#include <Uefi.h>

#include <Library/BaseMemoryLib.h>
#include <Library/BitmapLib.h>
#include <Library/KeypadDeviceLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>

#include <Protocol/MtkPmic.h>

#define MTK_KP_BASE             0x10010000
#define MTK_KP_MEM1             0x0004
#define MTK_KP_MEMS             5
#define MTK_HW_KEY_VOLUME_UP    0

STATIC MTK_PMIC_PROTOCOL *mPmicProtocol = NULL;

typedef struct {
  KEY_CONTEXT EfiKeyContext;
} KEY_CONTEXT_PRIVATE;

UINTN gBitmapScanCodes[BITMAP_NUM_WORDS(0x18)]    = {0};
UINTN gBitmapUnicodeChars[BITMAP_NUM_WORDS(0x7f)] = {0};

EFI_KEY_DATA gKeyDataPowerDown      = {.Key = {.ScanCode = SCAN_RIGHT,}};
EFI_KEY_DATA gKeyDataPowerUp        = {.Key = {.ScanCode = SCAN_LEFT,}};
EFI_KEY_DATA gKeyDataPowerLongpress = {.Key = {.ScanCode = SCAN_ESC,}};

#define MS2NS(ms) (((UINT64)(ms)) * 1000000ULL)

STATIC
inline
VOID
KeySetState (
  UINT16  ScanCode,
  CHAR16  UnicodeChar,
  BOOLEAN Value)
{
  if (ScanCode && ScanCode < 0x18) {
    if (Value) {
      BitmapSet (gBitmapScanCodes, ScanCode);
    } else {
      BitmapClear (gBitmapScanCodes, ScanCode);
    }
  }

  if (UnicodeChar && UnicodeChar < 0x7f) {
    if (Value) {
      BitmapSet (gBitmapUnicodeChars, ScanCode);
    } else {
      BitmapClear (gBitmapUnicodeChars, ScanCode);
    }
  }
}

STATIC
inline
BOOLEAN
KeyGetState (
  UINT16 ScanCode,
  CHAR16 UnicodeChar)
{
  if (ScanCode && ScanCode < 0x18) {
    if (!BitmapTest (gBitmapScanCodes, ScanCode)) {
      return FALSE;
    }
  }

  if (UnicodeChar && UnicodeChar < 0x7f) {
    if (!BitmapTest (gBitmapUnicodeChars, ScanCode)) {
      return FALSE;
    }
  }

  return TRUE;
}

STATIC
inline
VOID
LibKeyInitializeKeyContext (KEY_CONTEXT *Context)
{
  SetMem (&Context->KeyData, sizeof (Context->KeyData), 0);
  Context->Time      = 0;
  Context->State     = KEYSTATE_RELEASED;
  Context->Repeat    = FALSE;
  Context->Longpress = FALSE;
}

STATIC
inline
VOID
LibKeyUpdateKeyStatus (
  KEY_CONTEXT       *Context,
  KEYPAD_RETURN_API *KeypadReturnApi,
  BOOLEAN            IsPressed,
  UINT64             Delta)
{
  KeySetState (Context->KeyData.Key.ScanCode, Context->KeyData.Key.UnicodeChar, IsPressed);
  Context->Time += Delta;

  switch (Context->State) {
    case KEYSTATE_RELEASED:
      if (IsPressed) {
        Context->Time  = 0;
        Context->State = KEYSTATE_PRESSED;
      }
      break;

    case KEYSTATE_PRESSED:
      if (IsPressed) {
        if (Context->Repeat && Context->Time >= MS2NS (100)) {
          KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &Context->KeyData);
          Context->Time   = 0;
          Context->Repeat = TRUE;
        } else if (!Context->Longpress && Context->Time >= MS2NS (500)) {
          if (Context->KeyData.Key.UnicodeChar == CHAR_CARRIAGE_RETURN) {
            if (KeyGetState (SCAN_DOWN, 0)) {
              KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &gKeyDataPowerDown);
            } else if (KeyGetState (SCAN_UP, 0)) {
              KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &gKeyDataPowerUp);
            } else {
              KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &gKeyDataPowerLongpress);
            }
          } else {
            if (!KeyGetState (0, CHAR_CARRIAGE_RETURN)) {
              KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &Context->KeyData);
              Context->Time   = 0;
              Context->Repeat = TRUE;
            }
          }
          Context->Longpress = TRUE;
        }
      } else {
        if (!Context->Longpress) {
          KeypadReturnApi->PushEfikeyBufTail (KeypadReturnApi, &Context->KeyData);
          Context->State = KEYSTATE_LONGPRESS_RELEASE;
        } else if (Context->Time >= MS2NS (10)) {
          Context->Time      = 0;
          Context->Repeat    = FALSE;
          Context->Longpress = FALSE;
          Context->State     = KEYSTATE_RELEASED;
        }
      }
      break;

    case KEYSTATE_LONGPRESS_RELEASE:
      Context->Time      = 0;
      Context->Repeat    = FALSE;
      Context->Longpress = FALSE;
      Context->State     = KEYSTATE_RELEASED;
      break;

    default:
      ASSERT (FALSE);
      break;
  }
}

STATIC KEY_CONTEXT_PRIVATE KeyContextVolumeUp;
STATIC KEY_CONTEXT_PRIVATE KeyContextVolumeDown;
STATIC KEY_CONTEXT_PRIVATE KeyContextPower;

STATIC KEY_CONTEXT_PRIVATE *KeyList[] = { &KeyContextVolumeUp, &KeyContextVolumeDown, &KeyContextPower };

STATIC
VOID
KeypadLocatePmic (VOID)
{
  EFI_STATUS Status;

  if (mPmicProtocol != NULL) {
    return;
  }

  Status = gBS->LocateProtocol (&gMediaTekPmicProtocolGuid, NULL, (VOID **)&mPmicProtocol);
  if (EFI_ERROR (Status)) {
    mPmicProtocol = NULL;
  }
}

STATIC
BOOLEAN
KeypadHwKeyPressed (
  UINTN HwKeyCode)
{
  UINT16 State;

  if (HwKeyCode >= (MTK_KP_MEMS * 16)) {
    return FALSE;
  }

  State = MmioRead16 (MTK_KP_BASE + MTK_KP_MEM1 + ((HwKeyCode / 16) * 4));
  return (State & (1U << (HwKeyCode % 16))) == 0;
}

RETURN_STATUS
EFIAPI
KeypadDeviceConstructor (VOID)
{
  UINTN Index;

  for (Index = 0; Index < ARRAY_SIZE (KeyList); Index++) {
    ZeroMem (KeyList[Index], sizeof (*KeyList[Index]));
  }

  KeypadLocatePmic ();
  return RETURN_SUCCESS;
}

EFI_STATUS
EFIAPI
KeypadDeviceReset (KEYPAD_DEVICE_PROTOCOL *This)
{
  LibKeyInitializeKeyContext (&KeyContextVolumeUp.EfiKeyContext);
  KeyContextVolumeUp.EfiKeyContext.KeyData.Key.ScanCode = SCAN_UP;

  LibKeyInitializeKeyContext (&KeyContextVolumeDown.EfiKeyContext);
  KeyContextVolumeDown.EfiKeyContext.KeyData.Key.ScanCode = SCAN_DOWN;

  LibKeyInitializeKeyContext (&KeyContextPower.EfiKeyContext);
  KeyContextPower.EfiKeyContext.KeyData.Key.UnicodeChar = CHAR_CARRIAGE_RETURN;

  return EFI_SUCCESS;
}

EFI_STATUS
KeypadDeviceGetKeys (
  KEYPAD_DEVICE_PROTOCOL *This,
  KEYPAD_RETURN_API      *KeypadReturnApi,
  UINT64                  Delta)
{
  BOOLEAN IsPressed;

  KeypadLocatePmic ();

  // Volume Up: SoC keypad matrix bit 0 (0x10010004)
  IsPressed = KeypadHwKeyPressed (MTK_HW_KEY_VOLUME_UP);
  LibKeyUpdateKeyStatus (&KeyContextVolumeUp.EfiKeyContext, KeypadReturnApi, IsPressed, Delta);

  // Volume Down: MT6357 PMIC HOMEKEY (0x0024 bit 3)
  IsPressed = FALSE;
  if (mPmicProtocol != NULL) {
    mPmicProtocol->HomeButtonPressed (&IsPressed);
  }
  LibKeyUpdateKeyStatus (&KeyContextVolumeDown.EfiKeyContext, KeypadReturnApi, IsPressed, Delta);

  // Power: MT6357 PMIC PWRKEY (0x0024 bit 1)
  IsPressed = FALSE;
  if (mPmicProtocol != NULL) {
    mPmicProtocol->PowerButtonPressed (&IsPressed);
  }
  LibKeyUpdateKeyStatus (&KeyContextPower.EfiKeyContext, KeypadReturnApi, IsPressed, Delta);

  return EFI_SUCCESS;
}
