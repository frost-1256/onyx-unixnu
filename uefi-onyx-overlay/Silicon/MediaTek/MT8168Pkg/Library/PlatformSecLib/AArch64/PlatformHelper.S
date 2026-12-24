// SPDX-License-Identifier: BSD-2-Clause-Patent
// MediaTek MT8168 SEC early entry: drop from EL2 to EL1h if entered in EL2
// (amazon-onyx normally enters in EL1h from LK/U-Boot, in which case return).

#include <AsmMacroLib.h>

ASM_FUNC (PlatformAssemblyInitialize)
  EL1_OR_EL2 (x0)
1:ret
// Switch to EL1h
2:mov x0, #(1 << 31)
  msr hcr_el2, x0

  msr elr_el2, x30

  mov x0, #0x3C5 // EL1h, DAIF masked
  msr spsr_el2, x0
  isb
  eret
