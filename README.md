# onyx-unixnu — iOS 16.7.16 (UniXNU) on Amazon Fire HD 8 (2020 / `onyx`)

Bring-up configs, XNU patches, EDK2 UEFI board support, storage driver patches, and microSD installation scripts for running **iOS 16.7.16 (`20H392`)** via **[UniXNU](https://github.com/UniXNU/UniXNU)** on the **Amazon Fire HD 8 (10th Gen / 2020, `KFONWI` / `amazon-onyx`, MediaTek MT8168)**.

> **Disclaimer**: This repository contains **only** our original board definitions, device trees, XNU/UEFI/driver patches, documentation, and build/flash scripts. No copyrighted Apple iOS IPSWs, kernelcaches, dyld shared caches, or rootfs images are included.

## Status (Verified on Real Hardware)

- **Boots iOS 16.7.16 (`20H392`) XNU kernel + full userspace (`launchd` -> SpringBoard)** on real Amazon Fire HD 8 (2020 / MT8168) hardware from microSD (`MSDC1`)
- **800×1280 portrait display**, **Goodix GT9110 touchscreen**, **microSD native storage (`NativeEmmc` / MSDC1)**, and **non-destructive microSD install** via U-Boot fastboot (internal eMMC untouched)
- **4K code-signing helper (`scripts/sign-ios-4k.py`)** and prelinked kernel / first-boot / userdata builders included

## Repository Layout

- `UniXNU-MT8168-common/` — MediaTek MT8168 SoC configuration (`soc.toml`), common DTS, and XNU patches
- `UniXNU-onyx/` — Amazon Fire HD 8 (`onyx`) board definition (`board.toml`), DTS, board-specific XNU patches, and helpers
- `uefi-onyx-overlay/` — Amazon `onyx` UEFI platform files (`Platforms/Amazon/`, `MT8168Pkg/`, `MT6357PmicDxe/`, `onyx.toml`, `build-onyx.sh`) for Mu/EDK2 (`uefi-merlinx`)
- `unixnu-profiles/ios-16.7.16-20H392/` — UniXNU OS profile for iOS 16.7.16 (`20H392`)
- `patches/` — Clean `git diff` patches against upstream `uefi-merlinx`, `NativeEmmc`, and `UniXNU` drivers (`ArmCpu`, `DarwinBoot`, `RamBlock`)
- `scripts/` — Nix toolchain setup, prelink builder, first-boot/userdata/SD image builders, 4K Mach-O signer, and U-Boot fastboot microSD flasher
- `docs/` — MT8168 / `amazon-onyx` hardware specification notes (`HARDWARE_SPEC.md`, `hwspec/`)
- `shell.nix` — Reproducible Nix development shell

## Prerequisites

- Unlocked Amazon Fire HD 8 (2020 / `onyx`) running **[mainline U-Boot for `onyx`](https://github.com/frost-1256/onyx-linux/tree/mainline-7.4/uboot)** (`2027.01-rc4-onyx` with microSD fastboot support)
- Upstream checkouts of [UniXNU](https://github.com/UniXNU/UniXNU), `uefi-merlinx` (Mu/EDK2), and [NativeEmmc](https://github.com/Dracen-W/NativeEmmc)
- Your own iOS 16.7.16 (`20H392`) IPSW and Linux host with Nix (`shell.nix`)

## Build & Installation Guide

### 1. Download Prebuilt UEFI & Device Trees (Optional)

To skip compiling Project Mu / EDK2 UEFI from scratch, download `Mu-onyx-ram.bin`, `Mu-onyx-boot.img`, `BootShim.bin`, `onyx.dtb`, and `onyx.adt` from **[Releases (`v0.1.0`)](https://github.com/frost-1256/onyx-unixnu/releases/latest)** and place them in `out/`.

### 2. Apply Patches to Upstream Sources

```bash
git clone https://github.com/frost-1256/onyx-unixnu.git
cd onyx-unixnu

# Clone upstream UniXNU and NativeEmmc, then apply onyx patches
git clone --recursive https://github.com/UniXNU/UniXNU.git
git clone https://github.com/Dracen-W/NativeEmmc.git

git -C NativeEmmc apply ../patches/NativeEmmc.patch
git -C UniXNU apply ../patches/UniXNU-root.patch
git -C UniXNU/drivers/ArmCpu     apply ../../../patches/UniXNU-drivers-ArmCpu.patch
git -C UniXNU/drivers/DarwinBoot apply ../../../patches/UniXNU-drivers-DarwinBoot.patch
git -C UniXNU/drivers/RamBlock   apply ../../../patches/UniXNU-drivers-RamBlock.patch
cp -a unixnu-profiles/ios-16.7.16-20H392 UniXNU/profiles/os/
```

*(If rebuilding UEFI from `uefi-merlinx`, copy `uefi-onyx-overlay/*` into your `uefi-merlinx` checkout, apply `patches/uefi-onyx.patch`, and run `./build-onyx.sh`.)*

### 3. Build Prelinked XNU Kernel & iOS 16.7.16 microSD Images

Enter the Nix environment (`nix-shell shell.nix`), set up the Darwin/LLVM toolchain, and build the prelinked kernel + rootfs/userdata images using your iOS 16.7.16 (`20H392`) IPSW:

```bash
nix-shell shell.nix --run "python3 scripts/setup-nix-toolchain.py"
nix-shell shell.nix --run "./scripts/build-onyx-prelink.sh /path/to/iPhone_5.5_P3_16.7.16_20H392_Restore.ipsw"
nix-shell shell.nix --run "./scripts/build-onyx-sdcard.sh"
```

### 4. Flash to microSD & Boot via U-Boot Fastboot

1. Insert a **32 GB+ microSD card** into your Fire HD 8 and boot into U-Boot fastboot (`18d1:4ee0`).
2. Flash the boot/rootfs partitions onto microSD (`mmc 1` only — internal eMMC untouched):
   ```bash
   ./scripts/flash-onyx-sd-fastboot.sh
   ```
3. RAM-boot Project Mu UEFI (`Mu-onyx-ram.bin` + `onyx.dtb`) from U-Boot fastboot to launch DarwinBoot -> iOS 16.7.16:
   ```bash
   fastboot stage out/Mu-onyx-ram.bin
   fastboot oem run:"cp.b 0x60400000 0x41000000 $(printf 0x%x $(stat -c%s out/Mu-onyx-ram.bin))"
   fastboot stage out/onyx.dtb
   fastboot oem run:"cp.b 0x60400000 0x41800000 $(printf 0x%x $(stat -c%s out/onyx.dtb))"
   fastboot oem run:"setenv fdt_high 0xffffffffffffffff"
   fastboot oem run:"booti 0x41000000 - 0x41800000"
   ```

## Related Projects

- [`onyx-linux`](https://github.com/frost-1256/onyx-linux) — Mainline Linux / postmarketOS for Amazon Fire HD 8 (2020 / `onyx`)
- [`onyx-winrt`](https://github.com/frost-1256/onyx-winrt) — Windows RT 8.1 ARM32 on Amazon Fire HD 8 (`onyx-rt-hv` EL2 HV + ARM32 UEFI)
- [`onyx-w10m`](https://github.com/frost-1256/onyx-w10m) — Windows 10 Mobile ARM32 on Amazon Fire HD 8
- [`MaliMetal`](https://github.com/frost-1256/MaliMetal) — Metal API frontend and `metal2vulkan` translation for Mali-G52
