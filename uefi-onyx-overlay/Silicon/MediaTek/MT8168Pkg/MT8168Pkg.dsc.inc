##
#  MediaTek MT8168 (MT8365) Silicon Package DSC Include
#  SPDX-License-Identifier: BSD-2-Clause-Patent
##

[Defines]
  #
  # Timer & PMIC
  #
  USE_PHYSICAL_TIMER                         = 1
  PMIC_MODEL                                 = MT6357

!include MediaTekPkg/MediaTekPkg.dsc.inc

[BuildOptions]
  # Cortex-A53 is ARMv8.0-A (no ARMv8.2-A / RCPC / PAC)
  *_*_AARCH64_CC_FLAGS = -march=armv8-a+crypto

[PcdsFixedAtBuild]
  #
  # ACPI
  #
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemTableId|0x202038363138544D
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x8168

  #
  # CPU (4x Cortex-A53 SMP, 1 cluster)
  #
  gArmPlatformTokenSpaceGuid.PcdCoreCount|4
  gArmPlatformTokenSpaceGuid.PcdClusterCount|1

  #
  # GICv3
  #
  gArmTokenSpaceGuid.PcdGicDistributorBase|0x0C000000
  gArmTokenSpaceGuid.PcdGicRedistributorsBase|0x0C080000

  #
  # SMBIOS
  #
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosProcessorModel|"MediaTek (TM) MT8168 @ 2.00 GHz"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosProcessorPartNumber|"MT8168"

[LibraryClasses]
  #
  # SEC Libraries
  #
  PlatformSecLib|MT8168Pkg/Library/PlatformSecLib/PlatformSecLib.inf

  #
  # Custom Libraries
  #
  GpioImplLib|MT8168Pkg/Library/GpioImplLib/GpioImplLib.inf
  ClockImplLib|MT8168Pkg/Library/ClockImplLib/ClockImplLib.inf
  PmicWrapperImplLib|MT8168Pkg/Library/PmicWrapperImplLib/PmicWrapperImplLib.inf
  MsdcImplLib|MT8168Pkg/Library/MsdcImplLib/MsdcImplLib.inf
