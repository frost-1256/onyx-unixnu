##
#  Amazon Fire HD 8 (2020, onyx / KFONWI, MediaTek MT8168) UEFI Platform DSC
#  SPDX-License-Identifier: BSD-2-Clause-Patent
##

[Defines]
  PLATFORM_NAME                  = onyx
  PLATFORM_GUID                  = 4F4E5958-8168-4A01-9F20-20204B464F4E
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010005
  OUTPUT_DIRECTORY               = Build/onyxPkg
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = RELEASE|DEBUG
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = onyxPkg/onyx.fdf
  USE_CUSTOM_DISPLAY_DRIVER      = 0

!include MT8168Pkg/MT8168Pkg.dsc.inc

[PcdsFixedAtBuild]
  #
  # DDR Memory (2 GiB LPDDR4: 0x40000000..0xBFFFFFFF)
  #
  gArmTokenSpaceGuid.PcdSystemMemoryBase|0x40000000

  #
  # UEFI Stack
  #
  gArmPlatformTokenSpaceGuid.PcdCPUCoresStackBase|0x40000000
  gArmPlatformTokenSpaceGuid.PcdCPUCorePrimaryStackSize|0x40000

  #
  # SMBIOS
  #
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemManufacturer|"Amazon"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemModel|"Fire HD 8 (2020)"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"onyx"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemRetailSku|"KFONWI"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemBoardModel|"onyx_pvt1_1"

  #
  # Simple Frame Buffer (800x1280 ARGB8888 at 0xB7850000, stride 3200)
  #
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferWidth|800
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferHeight|1280
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferColorDepth|32
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferXOffset|0

  #
  # Storage
  #
  gMediaTekPkgTokenSpaceGuid.PcdStorageIsEMMC|TRUE

[LibraryClasses]
  #
  # Memory Libraries
  #
  MemoryMapLib|onyxPkg/Library/MemoryMapLib/MemoryMapLib.inf

  #
  # Input Libraries
  #
  KeypadDeviceLib|onyxPkg/Library/KeypadDeviceLib/KeypadDeviceLib.inf

  #
  # UniXNU Libraries
  #
  UniXNULib|UniXNUPkg/Library/UniXNULib/UniXNULib.inf
  FdtLib|MdePkg/Library/BaseFdtLib/BaseFdtLib.inf

[Components]
  #
  # Memory & Initrd
  #
  onyxPkg/Drivers/OnyxBootMemoryDxe/OnyxBootMemoryDxe.inf

  #
  # Input
  #
  SiliciumPkg/Drivers/KeypadDxe/KeypadDxe.inf
  SiliciumPkg/Drivers/KeypadDeviceDxe/KeypadDeviceDxe.inf

  #
  # UniXNU
  #
  UniXNUPkg/Application/UniXNU/UniXNU.inf
  UniXNUPkg/Driver/UniXNUDxe/UniXNUDxe.inf
  DarwinBootPkg/Driver/DarwinBoot.inf
