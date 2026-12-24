// SPDX-License-Identifier: BSD-2-Clause-Patent
// MediaTek MT8168 / MT8365 GPIO/Pinctrl layout (base 0x10005000).
// Verified against pinctrl-mt8365.c & amazon-onyx TRM Vol. 2:
//   DIR=0x000, DOUT=0x0A0, DIN=0x140, MODE=0x1E0 (10 pins/reg, 3 bits/pin), 156 pins (0..155).

#include <Library/GpioImplLib.h>

MTK_GPIO_PLATFORM_INFO gPlatformInfo = {
  .SetOffset      = 0x4,
  .ResetOffset    = 0x8,
  .DirOffset      = 0x000,
  .DataOutOffset  = 0x0A0,
  .DataInOffset   = 0x140,
  .ModeOffset     = 0x1E0,
  .MaxPin         = 155,
  .ModePinsPerReg = 10,
  .ModeBitsPerPin = 3,
};
