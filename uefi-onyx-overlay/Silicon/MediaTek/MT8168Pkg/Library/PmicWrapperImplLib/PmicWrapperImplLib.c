// SPDX-License-Identifier: BSD-2-Clause-Patent
// MediaTek MT8168 / MT8365 PMIC Wrapper (PWRAP, base 0x1000D000).
// Note: PWRAP_INIT_DONE2 is at +0x0A0 on MT8168 (vs +0x094 on MT6768).

#include <Library/PmicWrapperImplLib.h>

MTK_PMIC_WRAPPER_PLATFORM_INFO gPlatformInfo = {
  .RegMap = {
    [PmicWrapperInitDone2]   = 0x0A0,
    [PmicWrapperWacs2Cmd]    = 0xC20,
    [PmicWrapperWacs2RData]  = 0xC24,
    [PmicWrapperWacs2VldClr] = 0xC28,
  },
  .ArbCapabilities = FALSE,
};
