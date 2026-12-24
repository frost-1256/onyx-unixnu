/** @file
  Boot memory registration and initrd RAM-disk publication for Amazon Fire HD 8 (2020, onyx).

  Works identically when chainloaded from Mainline U-Boot (`booti`) or stock MediaTek LK:
  * Reads the FDT pointer passed in x0 (saved by SiliciumPkg SEC in gSiliciumEntryArgHobGuid).
  * Maps and reserves the FDT and any /chosen linux,initrd-start..end range in GCD.
  * Publishes the initrd FAT image as a read-only EFI_BLOCK_IO_PROTOCOL volume for UniXNU/DarwinBoot.
  * Registers all remaining safe Non-Secure DRAM pools into GCD, dynamically excluding the
    FDT and initrd spans so no allocator overwrites them regardless of bootloader load addresses.
  * Clears LK's Layer 3 mode-text overlay buffer (0xB7C38000) so GOP output on Layer 0 is clean.

  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Pi/PiDxeCis.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DxeServicesTableLib.h>
#include <Library/FdtLib.h>
#include <Library/HobLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/BlockIo.h>
#include <Protocol/DevicePath.h>

#define RAM_BLOCK_SIZE          512
#define FDT_HEADER_WINDOW_SIZE  (2 * SIZE_4KB)
#define FDT_MAX_SIZE            (16 * SIZE_1MB)

// LK's Layer 3 overlay framebuffer (800x1280 ARGB8888) sits immediately after Layer 0 (0xB7850000).
#define ONYX_FB_OVERLAY_BASE    0xB7C38000ULL
#define ONYX_FB_OVERLAY_SIZE    (800ULL * 1280ULL * 4ULL)

typedef struct {
  UINT64       Base;
  UINT64       End;
  CONST CHAR8  *Name;
} MEMORY_SPAN;

// Safe Non-Secure DRAM spans on amazon-onyx (2 GiB LPDDR4), strictly excluding:
//   0x40000000..0x43F7FFFF (UEFI Stack / FD / DXE Heap)
//   0x50000000..0x517FFFFF (ADSP Reserved)
//   0x54400000..0x5462FFFF (Pstore + ATF MPU-locked)
//   0xB4E00000..0xBFFFFFFF (TEE Protected + Display FB + PICACHU + MTEE + log_store)
STATIC CONST MEMORY_SPAN mAvailableMemory[] = {
  { 0x43F80000ULL, 0x50000000ULL, "low-43f8"  },
  { 0x51800000ULL, 0x54400000ULL, "mid-5180"  },
  { 0x54630000ULL, 0xB4E00000ULL, "high-5463" },
};

STATIC MEMORY_SPAN mDynamicExclusions[2];
STATIC UINTN       mDynamicExclusionCount = 0;

STATIC
UINT64
ReadCells (
  IN CONST VOID  *Data,
  IN UINT32      Cells
  )
{
  if (Cells == 2) {
    return Fdt64ToCpu (ReadUnaligned64 (Data));
  }
  return Fdt32ToCpu (ReadUnaligned32 (Data));
}

STATIC
VOID
RecordExclusion (
  IN UINT64       Base,
  IN UINT64       End,
  IN CONST CHAR8  *Name
  )
{
  if (mDynamicExclusionCount >= ARRAY_SIZE (mDynamicExclusions)) {
    return;
  }
  mDynamicExclusions[mDynamicExclusionCount].Base = Base & ~((UINT64)SIZE_4KB - 1);
  mDynamicExclusions[mDynamicExclusionCount].End  = ALIGN_VALUE (End, SIZE_4KB);
  mDynamicExclusions[mDynamicExclusionCount].Name = Name;
  mDynamicExclusionCount++;
}

STATIC
EFI_STATUS
MapReserved (
  IN UINT64       Start,
  IN UINT64       End,
  IN CONST CHAR8  *Name
  )
{
  EFI_STATUS                       Status;
  EFI_GCD_MEMORY_SPACE_DESCRIPTOR  Descriptor;
  EFI_PHYSICAL_ADDRESS             Allocation;
  UINT64                           Base;
  UINT64                           Limit;
  UINT64                           Length;
  UINTN                            Pages;
  BOOLEAN                          Added;
  BOOLEAN                          Allocated;

  if (End <= Start) {
    return EFI_INVALID_PARAMETER;
  }

  Base   = Start & ~((UINT64)SIZE_4KB - 1);
  Limit  = ALIGN_VALUE (End, SIZE_4KB);
  Length = Limit - Base;

  Status = gDS->GetMemorySpaceDescriptor (Base, &Descriptor);
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "ONYXMEM: %a 0x%lx-0x%lx: no descriptor %r\n", Name, Base, Limit, Status));
    return Status;
  }

  if (Descriptor.GcdMemoryType == EfiGcdMemoryTypeMemoryMappedIo) {
    return EFI_UNSUPPORTED;
  }

  Added     = FALSE;
  Allocated = FALSE;
  Pages     = 0;

  if (Descriptor.GcdMemoryType == EfiGcdMemoryTypeNonExistent) {
    Status = gDS->AddMemorySpace (
                    EfiGcdMemoryTypeReserved,
                    Base,
                    Length,
                    EFI_MEMORY_UC | EFI_MEMORY_WC | EFI_MEMORY_WT | EFI_MEMORY_WB
                    );
    if (EFI_ERROR (Status)) {
      DEBUG ((DEBUG_ERROR, "ONYXMEM: %a 0x%lx-0x%lx add failed %r\n", Name, Base, Limit, Status));
      return Status;
    }
    Added = TRUE;
  } else if (Descriptor.GcdMemoryType == EfiGcdMemoryTypeSystemMemory) {
    Pages      = EFI_SIZE_TO_PAGES (Length);
    Allocation = Base;
    Status     = gBS->AllocatePages (AllocateAddress, EfiReservedMemoryType, Pages, &Allocation);
    if (EFI_ERROR (Status) || (Allocation != Base)) {
      if (!EFI_ERROR (Status)) {
        gBS->FreePages (Allocation, Pages);
        Status = EFI_OUT_OF_RESOURCES;
      }
      return Status;
    }
    Allocated = TRUE;
  } else if (Descriptor.GcdMemoryType != EfiGcdMemoryTypeReserved) {
    return EFI_UNSUPPORTED;
  }

  Status = gDS->SetMemorySpaceAttributes (Base, Length, EFI_MEMORY_WB);
  if (EFI_ERROR (Status)) {
    if (Added) {
      gDS->RemoveMemorySpace (Base, Length);
    }
    if (Allocated) {
      gBS->FreePages (Base, Pages);
    }
    return Status;
  }

  DEBUG ((DEBUG_INFO, "ONYXMEM: %a 0x%lx-0x%lx mapped WB reserved\n", Name, Base, Limit - 1));
  return EFI_SUCCESS;
}

STATIC
VOID
AddRamChunk (
  IN UINT64       Base,
  IN UINT64       End,
  IN CONST CHAR8  *Name
  )
{
  EFI_STATUS  Status;
  UINT64      Length;

  if (End <= Base) {
    return;
  }

  Length = End - Base;
  Status = gDS->AddMemorySpace (
                  EfiGcdMemoryTypeSystemMemory,
                  Base,
                  Length,
                  EFI_MEMORY_UC | EFI_MEMORY_WC | EFI_MEMORY_WT | EFI_MEMORY_WB
                  );
  if (!EFI_ERROR (Status)) {
    Status = gDS->SetMemorySpaceAttributes (Base, Length, EFI_MEMORY_WB);
    if (EFI_ERROR (Status)) {
      gDS->RemoveMemorySpace (Base, Length);
    }
  }

  DEBUG ((DEBUG_INFO, "ONYXMEM: RAM %a 0x%lx-0x%lx %r\n", Name, Base, End - 1, Status));
}

STATIC
VOID
AddAvailableMemory (
  VOID
  )
{
  UINTN  Index;

  // Subtract dynamic FDT/initrd exclusions (at most 2) from each span before registering.
  for (Index = 0; Index < ARRAY_SIZE (mAvailableMemory); Index++) {
    MEMORY_SPAN  Pieces[4];
    UINTN        PieceCount = 1;
    UINTN        ExIdx;

    Pieces[0] = mAvailableMemory[Index];

    for (ExIdx = 0; ExIdx < mDynamicExclusionCount; ExIdx++) {
      MEMORY_SPAN  NextPieces[4];
      UINTN        NextCount = 0;
      UINT64       ExBase    = mDynamicExclusions[ExIdx].Base;
      UINT64       ExEnd     = mDynamicExclusions[ExIdx].End;
      UINTN        P;

      for (P = 0; P < PieceCount; P++) {
        UINT64  B = Pieces[P].Base;
        UINT64  E = Pieces[P].End;

        if ((ExEnd <= B) || (ExBase >= E)) {
          if (NextCount < ARRAY_SIZE (NextPieces)) {
            NextPieces[NextCount++] = Pieces[P];
          }
          continue;
        }
        if ((ExBase > B) && (NextCount < ARRAY_SIZE (NextPieces))) {
          NextPieces[NextCount].Base = B;
          NextPieces[NextCount].End  = ExBase;
          NextPieces[NextCount].Name = Pieces[P].Name;
          NextCount++;
        }
        if ((ExEnd < E) && (NextCount < ARRAY_SIZE (NextPieces))) {
          NextPieces[NextCount].Base = ExEnd;
          NextPieces[NextCount].End  = E;
          NextPieces[NextCount].Name = Pieces[P].Name;
          NextCount++;
        }
      }

      CopyMem (Pieces, NextPieces, sizeof (MEMORY_SPAN) * NextCount);
      PieceCount = NextCount;
    }

    for (ExIdx = 0; ExIdx < PieceCount; ExIdx++) {
      AddRamChunk (Pieces[ExIdx].Base, Pieces[ExIdx].End, Pieces[ExIdx].Name);
    }
  }
}

#pragma pack(1)
typedef struct {
  VENDOR_DEVICE_PATH        Vendor;
  EFI_DEVICE_PATH_PROTOCOL  End;
} RAM_BLOCK_DEVICE_PATH;
#pragma pack()

STATIC RAM_BLOCK_DEVICE_PATH  mDevicePath = {
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { (UINT8)sizeof (VENDOR_DEVICE_PATH), (UINT8)(sizeof (VENDOR_DEVICE_PATH) >> 8) } },
    { 0x4F4E5958, 0x8168, 0x4296, { 0xA8, 0xD2, 0x07, 0x28, 0x62, 0xC8, 0x50, 0x03 } }
  },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

STATIC UINT8               *mRamBase;
STATIC EFI_BLOCK_IO_MEDIA  mMedia;

STATIC
EFI_STATUS
EFIAPI
RamBlockReset (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN BOOLEAN                ExtendedVerification
  )
{
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
RamBlockRead (
  IN  EFI_BLOCK_IO_PROTOCOL  *This,
  IN  UINT32                 MediaId,
  IN  EFI_LBA                Lba,
  IN  UINTN                  BufferSize,
  OUT VOID                   *Buffer
  )
{
  if (Buffer == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  if (MediaId != mMedia.MediaId) {
    return EFI_MEDIA_CHANGED;
  }
  if ((BufferSize % RAM_BLOCK_SIZE) != 0) {
    return EFI_BAD_BUFFER_SIZE;
  }
  if ((Lba > mMedia.LastBlock) || ((BufferSize / RAM_BLOCK_SIZE) > (mMedia.LastBlock + 1 - Lba))) {
    return EFI_INVALID_PARAMETER;
  }

  CopyMem (Buffer, mRamBase + Lba * RAM_BLOCK_SIZE, BufferSize);
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
RamBlockWrite (
  IN EFI_BLOCK_IO_PROTOCOL  *This,
  IN UINT32                 MediaId,
  IN EFI_LBA                Lba,
  IN UINTN                  BufferSize,
  IN VOID                   *Buffer
  )
{
  return EFI_WRITE_PROTECTED;
}

STATIC
EFI_STATUS
EFIAPI
RamBlockFlush (
  IN EFI_BLOCK_IO_PROTOCOL  *This
  )
{
  return EFI_SUCCESS;
}

STATIC EFI_BLOCK_IO_PROTOCOL  mBlockIo = {
  EFI_BLOCK_IO_PROTOCOL_REVISION,
  &mMedia,
  RamBlockReset,
  RamBlockRead,
  RamBlockWrite,
  RamBlockFlush
};

STATIC
EFI_STATUS
MapDeviceTree (
  IN  UINT64  Dtb,
  OUT VOID    **Fdt,
  OUT UINT32  *TotalSize
  )
{
  EFI_STATUS  Status;
  UINT64      HeaderBase;
  UINT64      HeaderEnd;
  UINT64      ActualEnd;
  UINT32      Total;

  HeaderBase = Dtb & ~((UINT64)SIZE_4KB - 1);
  HeaderEnd  = HeaderBase + FDT_HEADER_WINDOW_SIZE;
  Status     = MapReserved (HeaderBase, HeaderEnd, "fdt-header");
  if (EFI_ERROR (Status)) {
    return Status;
  }

  if (FdtCheckHeader ((VOID *)(UINTN)Dtb) != 0) {
    DEBUG ((DEBUG_WARN, "ONYXMEM: x0 0x%lx is not an FDT\n", Dtb));
    return EFI_INVALID_PARAMETER;
  }

  Total = FdtTotalSize ((VOID *)(UINTN)Dtb);
  if ((Total < sizeof (FDT_HEADER)) || (Total > FDT_MAX_SIZE)) {
    return EFI_INVALID_PARAMETER;
  }

  ActualEnd = ALIGN_VALUE (Dtb + (UINT64)Total, SIZE_4KB);
  if (ActualEnd > HeaderEnd) {
    Status = MapReserved (HeaderEnd, ActualEnd, "fdt");
    if (EFI_ERROR (Status)) {
      return Status;
    }
  }

  RecordExclusion (HeaderBase, ActualEnd, "fdt");
  *Fdt       = (VOID *)(UINTN)Dtb;
  *TotalSize = Total;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
PublishRamVolume (
  IN UINT64  Start,
  IN UINT64  Size
  )
{
  EFI_STATUS  Status;
  EFI_HANDLE  Handle;

  Size = Size & ~((UINT64)RAM_BLOCK_SIZE - 1);
  if (Size < RAM_BLOCK_SIZE) {
    return EFI_NOT_FOUND;
  }

  Status = MapReserved (Start, Start + Size, "initrd");
  if (EFI_ERROR (Status)) {
    return Status;
  }
  RecordExclusion (Start, Start + Size, "initrd");

  mRamBase                = (UINT8 *)(UINTN)Start;
  mMedia.MediaId          = 1;
  mMedia.RemovableMedia   = FALSE;
  mMedia.MediaPresent     = TRUE;
  mMedia.LogicalPartition = FALSE;
  mMedia.ReadOnly         = TRUE;
  mMedia.WriteCaching     = FALSE;
  mMedia.BlockSize        = RAM_BLOCK_SIZE;
  mMedia.IoAlign          = 1;
  mMedia.LastBlock        = (Size / RAM_BLOCK_SIZE) - 1;

  Handle = NULL;
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEfiDevicePathProtocolGuid,
                  &mDevicePath,
                  &gEfiBlockIoProtocolGuid,
                  &mBlockIo,
                  NULL
                  );
  if (!EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "ONYXMEM: initrd block device 0x%lx size 0x%lx\n", Start, Size));
  }
  return Status;
}

STATIC
EFI_STATUS
PublishInitrd (
  IN CONST VOID  *Fdt
  )
{
  INT32       Chosen;
  CONST VOID  *StartProp;
  CONST VOID  *EndProp;
  INT32       StartLength;
  INT32       EndLength;
  UINT64      Start;
  UINT64      End;

  Chosen = FdtPathOffset (Fdt, "/chosen");
  if (Chosen < 0) {
    return EFI_NOT_FOUND;
  }

  StartProp = FdtGetProp (Fdt, Chosen, "linux,initrd-start", &StartLength);
  EndProp   = FdtGetProp (Fdt, Chosen, "linux,initrd-end", &EndLength);
  if ((StartProp == NULL) || (EndProp == NULL) ||
      ((StartLength != 4) && (StartLength != 8)) ||
      ((EndLength != 4) && (EndLength != 8)))
  {
    return EFI_NOT_FOUND;
  }

  Start = ReadCells (StartProp, StartLength / 4);
  End   = ReadCells (EndProp, EndLength / 4);
  if ((Start == 0) || (End <= Start)) {
    return EFI_NOT_FOUND;
  }

  return PublishRamVolume (Start, End - Start);
}

STATIC
EFI_STATUS
ProbeFallbackInitrd (
  VOID
  )
{
  // Fallback for U-Boot ramboot: probe fixed staging base 0x55000000 for a
  // valid FAT32 volume BPB (0xAA55 signature, "FAT32   " at 0x52, TotSec32).
  CONST UINT64  Base = 0x55000000ULL;
  EFI_STATUS    Status;
  CONST UINT8   *Bpb;
  UINT16        BytesPerSec;
  UINT32        TotSec32;
  UINT64        Size;

  Status = MapReserved (Base, Base + SIZE_4KB, "initrd-probe");
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Bpb         = (CONST UINT8 *)(UINTN)Base;
  BytesPerSec = ReadUnaligned16 ((CONST UINT16 *)(Bpb + 11));
  TotSec32    = ReadUnaligned32 ((CONST UINT32 *)(Bpb + 32));
  if ((ReadUnaligned16 ((CONST UINT16 *)(Bpb + 510)) != 0xAA55) ||
      (CompareMem (Bpb + 0x52, "FAT32   ", 8) != 0) ||
      (BytesPerSec != 512) || (TotSec32 < 65536) || (TotSec32 > (256U * 2048U)))
  {
    gDS->RemoveMemorySpace (Base, SIZE_4KB);
    return EFI_NOT_FOUND;
  }

  Size = (UINT64)TotSec32 * 512ULL;
  if ((Base + Size) > 0xB4E00000ULL) {
    gDS->RemoveMemorySpace (Base, SIZE_4KB);
    return EFI_INVALID_PARAMETER;
  }

  gDS->RemoveMemorySpace (Base, SIZE_4KB);
  DEBUG ((DEBUG_ERROR, "ONYXMEM: fallback FAT32 at 0x%lx (%lu bytes)\n", Base, Size));
  return PublishRamVolume (Base, Size);
}

EFI_STATUS
EFIAPI
OnyxBootMemoryDxeEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_HOB_GUID_TYPE  *Hob;
  EFI_STATUS         Status;
  UINT64             Dtb;
  UINT32             TotalSize;
  VOID               *Fdt;
  BOOLEAN            InitrdPublished;

  // Clear LK's Layer 3 mode-text overlay buffer (mapped WRITE_THROUGH in MemoryMapLib)
  // so GOP output on Layer 0 (0xB7850000) is completely unobstructed.
  ZeroMem ((VOID *)(UINTN)ONYX_FB_OVERLAY_BASE, ONYX_FB_OVERLAY_SIZE);

  InitrdPublished = FALSE;
  Hob = GetFirstGuidHob (&gSiliciumEntryArgHobGuid);
  if (Hob != NULL) {
    Dtb = *(UINT64 *)GET_GUID_HOB_DATA (Hob);
    DEBUG ((DEBUG_ERROR, "ONYXMEM: entry x0=0x%lx\n", Dtb));
    if ((Dtb >= 0x40000000ULL) && (Dtb < 0xB4E00000ULL) && ((Dtb & 3) == 0)) {
      Status = MapDeviceTree (Dtb, &Fdt, &TotalSize);
      if (!EFI_ERROR (Status)) {
        DEBUG ((DEBUG_ERROR, "ONYXMEM: FDT at 0x%lx (%u bytes)\n", Dtb, TotalSize));
        if (!EFI_ERROR (PublishInitrd (Fdt))) {
          InitrdPublished = TRUE;
        }
      }
    }
  }

  if (!InitrdPublished) {
    (VOID)ProbeFallbackInitrd ();
  }

  AddAvailableMemory ();
  return EFI_SUCCESS;
}
