/** @file
  Early SEC/PrePi physical memory and MMIO map for Amazon Fire HD 8 (2020, onyx, MT8168).

  Total LPDDR4 RAM: 2 GiB (0x40000000 .. 0xBFFFFFFF).
  Hardware-reserved carveouts (verified against amazon-onyx TRM Vol. 5 & live /proc/iomem):
    - 0x50000000..0x517FFFFF : ADSP reserved (24 MiB)
    - 0x54400000..0x545FFFFF : ram_console / pstore (2 MiB)
    - 0x54600000..0x5462FFFF : ATF secure monitor (192 KiB, EMI MPU locked!)
    - 0xB4E00000..0xB784FFFF : TEE protected DRAM (~42.3 MiB, writes silently ignored!)
    - 0xB7850000..0xB8407FFF : LK pre-initialized OVL0 3x 800x1280 ARGB8888 FB (~11.7 MiB)
    - 0xB8408000..0xBFFFFFFF : FB tail, PICACHU, ATF log, MTEE (MPU locked!), log_store

  Remaining usable RAM ranges and the bootloader-supplied FDT/initrd are registered
  later in DXE by OnyxBootMemoryDxe.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Library/MemoryMapLib.h>

STATIC
EFI_MEMORY_REGION_DESCRIPTOR
gMemoryDescriptor[] = {
  // Name, Address, Length, HobOption, ResourceType, ResourceAttribute, MemoryType, ArmAttribute

  // Core UEFI regions (must match Resources/Configs/onyx.toml [uefi_fd])
  {"UEFI Stack",         0x40000000, 0x00040000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"UEFI FD",            0x40080000, 0x00300000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},
  {"DXE Heap",           0x40380000, 0x03C00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},

  // MediaTek secure-world, ADSP, and crash-log carveouts
  {"ADSP Reserved",      0x50000000, 0x01800000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},
  {"Pstore Reserved",    0x54400000, 0x00200000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},
  {"ATF Reserved",       0x54600000, 0x00030000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},

  // High-RAM TEE-protected carveout (writes ignored by EMI MPU)
  {"TEE Protected",      0xB4E00000, 0x02A50000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},

  // Pre-initialized LK OVL0 framebuffer (3x 800x1280 ARGB8888, WRITE_THROUGH for scanout)
  {"Display Reserved",   0xB7850000, 0x00BB8000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH},

  // High secure carveout (LK FB tail, PICACHU, ATF log, MTEE MPU-locked, log_store)
  {"High Secure",        0xB8408000, 0x07BF8000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK},

  // MT8168 SoC MMIO Register Regions
  {"GIC Distributor",    0x0C000000, 0x00010000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"GIC Redistributors", 0x0C080000, 0x00080000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Top Ck Gen",         0x10000000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Infra Cfg AO",       0x10001000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Pinctrl",            0x10005000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"WatchDog Timer",     0x10007000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"AP Mixed",           0x1000C000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"PMIC Wrapper",       0x1000D000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Keypad",             0x10010000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"UART0",              0x11002000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC-0",             0x11230000, 0x00010000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC-1",             0x11240000, 0x00010000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC Top-0",         0x11CD0000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"MSDC Top-1",         0x11C90000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE},
  {"Display OVL",        0x1400B000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}
};

VOID
GetMemoryMap (
  OUT EFI_MEMORY_REGION_DESCRIPTOR **MemoryDescriptor,
  OUT UINT8                         *MemoryDescriptorCount)
{
  *MemoryDescriptor      = gMemoryDescriptor;
  *MemoryDescriptorCount = ARRAY_SIZE (gMemoryDescriptor);
}
