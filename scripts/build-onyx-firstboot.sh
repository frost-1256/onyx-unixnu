#!/usr/bin/env bash
set -euo pipefail

# Build Stage 2a native-only 4 KiB XNU 8796.141.3 kernel + FAT32 UniXNU payload for amazon-onyx (MT8168).
# Runs inside: nix-shell /home/spring/onyx-unixnu/shell.nix --run /home/spring/onyx-unixnu/scripts/build-onyx-firstboot.sh

ROOT=/home/spring/onyx-unixnu
TREE="$ROOT/xnu-build"
OUT="$ROOT/out"
TOOLCHAIN="${UNIXNU_TOOLCHAIN:-$ROOT/toolchain}"
CLT="$TOOLCHAIN/CommandLineTools/usr"
XCTOOLCHAIN="$TOOLCHAIN/XcodeDefault.xctoolchain/usr"
FAKEROOT="$TREE/.cache/fakeroot"
JOBS="${JOBS:-$(nproc)}"

for req in \
  "$TOOLCHAIN/llvm/bin/clang" \
  "$CLT/bin/ld" \
  "$CLT/bin/xnu-host-cc" \
  "$CLT/libexec/migcom" \
  "$XCTOOLCHAIN/bin/iig" \
  "$TOOLCHAIN/bin/xcrun" \
  "$TOOLCHAIN/bin/plutil" \
  "$TOOLCHAIN/bin/codesign" \
  "$TOOLCHAIN/bin/lzfse"; do
  if [ ! -e "$req" ]; then
    echo "ERROR: missing toolchain component: $req" >&2
    exit 1
  fi
done

cd "$TREE"
mkdir -p "$OUT" build/onyx-firstboot

export LC_ALL=C
export ZERO_AR_DATE=1
export JOBS
export CLT_PREFIX="$CLT"
export XCTOOLCHAIN_PREFIX="$XCTOOLCHAIN"
export XNU_TOOLCHAIN_BIN="$CLT/bin $XCTOOLCHAIN/bin $TOOLCHAIN/bin"
export UNIXNU_SDKROOT="$FAKEROOT"
export UNIXNU_SDK_VERSION="16.7"
export UNIXNU_PLATFORM_PATH="$FAKEROOT/Platforms/iPhoneOS.platform"
export CROSS_CLANG="$TOOLCHAIN/llvm/bin/clang"
export DARWIN_TRIPLE="arm64-apple-ios16.7"
export CROSS_EXTRA_FLAGS="-mllvm -disable-atexit-based-global-dtor-lowering"
export CCC_OVERRIDE_OPTIONS="# +-Wno-missing-designated-field-initializers +-Wno-unused-but-set-global"

# OS profile (iOS 16.7.16 / 20H392 / xnu-8796.141.3)
export UNIXNU_XNU_TAG="xnu-8796.141.3"
export UNIXNU_XNU_COMMIT=""
export UNIXNU_XNU_DARWIN="22.6.0"
export UNIXNU_XNU_VERSION="8796.141.3"
export UNIXNU_IOS_VERSION="16.7"
export UNIXNU_XNU_ARCH="arm64"
export UNIXNU_DRIVERKIT_TAG="xnu-8796.141.3"
export UNIXNU_TRUSTCACHE_TAG="xnu-8796.101.5"
export UNIXNU_PATCH_LIST="$TREE/build/onyx-firstboot/xnu-patches.list"
export UNIXNU_DEVICE="$ROOT/UniXNU-onyx"
export UNIXNU_UEFI="$ROOT/uefi-onyx"

# Put Mach-O toolchain & shims ahead of system PATH for XNU make
export PATH="$CLT/bin:$TOOLCHAIN/bin:$PATH"

# Stage 2a native-only 4 KiB kernel flags (Cortex-A53 ARMv8.0-A: no PAN, no 16K pages)
export XNU_ARM64_16K_PAGES=0
export XNU_NATIVE_PAN=0
export XNU_NATIVE_ARCH_TIMER=1
export XNU_NATIVE_CS_HASH_CACHE=1
export XNU_SOURCE_CORECRYPTO14=1
export XNU_CRYPTO_BOOTSTRAP=source
export XNU_SOURCE_PTHREAD=1
export XNU_ARM_DT_PLATFORM=1
export XNU_ARMCPU=1
export XNU_ARMVIRT_PLATFORM=0
export XNU_NATIVE_AES=0
export XNU_NATIVE_EMMC=0
export XNU_NATIVE_RAM_BLOCK=0
export XNU_NATIVE_MOBILE_DISPLAY=0
export XNU_NATIVE_LEGACY_DISPLAY=0
export XNU_SHENG_PMGR=0
export XNU_TRUST_CACHE_RUNTIME=0
export XNU_DT_PANIC_REGION=0
export XNU_BOOT_PROGRESS=0
export XNU_EXTRA_LD_ARCHIVES="$TREE/build/onyx-stubs/libOnyxStubs.a"

echo "=== [1/5] Bootstrap pass (headers + compile records) ==="
RECORD="$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/osfmk/DEVELOPMENT/startup.o.json"
LINKLIST="$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/link.filelist"
CLOCK_H="$FAKEROOT/System/Library/Frameworks/Kernel.framework/Versions/A/Headers/kern/clock.h"
CLOCK_PH="$FAKEROOT/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders/kern/clock.h"
touch "$UNIXNU_PATCH_LIST"
if [ ! -f "$RECORD" ] || [ ! -f "$LINKLIST" ] || { [ ! -f "$CLOCK_H" ] && [ ! -f "$CLOCK_PH" ]; }; then
  XNU_BOOTSTRAP=1 bash scripts/build-xnu-4k-baseline.sh || {
    if [ ! -f "$RECORD" ] || [ ! -f "$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/link.filelist" ]; then
      echo "ERROR: bootstrap pass failed before generating compile records" >&2
      exit 1
    fi
    echo "Bootstrap pass stopped at final link as expected; compile records ready."
  }
fi

echo "=== [2/5] Build source kernel archives ==="
python3 scripts/build-corecrypto-14.py
python3 scripts/build-corecrypto-14.py --namespace
python3 scripts/build-arm-driver.py ArmDTPlatform
python3 scripts/build-arm-driver.py ArmCpu
python3 scripts/build-libpthread-kernel.py
python3 scripts/build-onyx-stubs.py

echo "=== [3/5] Final XNU 4 KiB link + source-crypto seal ==="
XNU_BOOTSTRAP=0 bash scripts/build-xnu-4k-baseline.sh

KERNEL_RAW="$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837.unstripped"
test -f "$KERNEL_RAW"
echo "Built native kernel: $KERNEL_RAW ($(stat -c%s "$KERNEL_RAW") bytes)"

echo "=== [4/5] Patch entry probe + on-screen panic renderer + generate ADT ==="
STAGE="$TREE/build/onyx-firstboot/stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/EFI/UniXNU/Payloads"
cp "$KERNEL_RAW" "$STAGE/EFI/UniXNU/Payloads/kernel.macho"

# patch-xnu-entry-probe.py compiles xnu-panic-screen.c with unwrapped ELF clang/lld
KERNEL_ARGS="-v serial=3 debug=0x14e -no_slto_panic wdt=-1 smp=1 armcpu-edge=1 armcpu-self-ipi=1"
if PATH="${CLANG_BIN}:$PATH" python3 scripts/patch-xnu-entry-probe.py \
    "$STAGE/EFI/UniXNU/Payloads/kernel.macho" --panic-screen --no-reset; then
  echo "Entry probe + panic screen patched cleanly."
  python3 scripts/seal-source-crypto-kernel.py \
    "$STAGE/EFI/UniXNU/Payloads/kernel.macho" --kernel-args "$KERNEL_ARGS"
else
  echo "WARNING: patch-xnu-entry-probe.py skipped (using unpatched sealed kernel)." >&2
fi

python3 "$ROOT/UniXNU-onyx/scripts/make-onyx-adt.py" \
  --output "$STAGE/EFI/UniXNU/Payloads/kernel.macho.adt" \
  --dram-size 0x80000000 \
  --owned-memory-size 0x58000000 \
  --owned-memory-excluded-ranges 16 \
  --cpu-regs 0,1,2,3 \
  --psci-method smc

cat > "$STAGE/EFI/UniXNU/unixnu.toml" <<EOF
version = 1
[boot]
timeout = 3
default = "xnu"
[kits]
autoload = false
[[entry]]
id = "xnu"
title = "UniXNU (onyx first-boot)"
type = "xnu"
path = "Payloads/kernel.macho"
args = "$KERNEL_ARGS"
[[entry]]
id = "reset"
title = "Restart"
type = "action"
action = "reset"
[[entry]]
id = "shutdown"
title = "Power off"
type = "action"
action = "shutdown"
EOF

echo "=== [5/5] Pack FAT32 payload image ==="
PAYLOAD="$OUT/payload-onyx.img"
rm -f "$PAYLOAD"
# FAT32 spec & EDK II EnhancedFatDxe require >= 65525 clusters (TotSec32 != 0),
# so minimum valid FAT32 volume size with 512B/sector & 1 sec/cluster is 36 MiB.
SIZE_MIB=36
SECTORS=$((SIZE_MIB * 2048))
MTOOLS_SKIP_CHECK=1 TZ=UTC mformat -C -F -T "$SECTORS" -v ONYX -N 53484e47 -i "$PAYLOAD" ::
MTOOLS_SKIP_CHECK=1 TZ=UTC mcopy -i "$PAYLOAD" -s -Q -m "$STAGE/EFI" ::/

cp "$STAGE/EFI/UniXNU/Payloads/kernel.macho" "$OUT/kernel-onyx.macho"
cp "$STAGE/EFI/UniXNU/Payloads/kernel.macho.adt" "$OUT/kernel-onyx.macho.adt"

echo "========================================"
echo "FIRST-BOOT PAYLOAD READY: $PAYLOAD"
ls -lh "$PAYLOAD" "$OUT/kernel-onyx.macho" "$OUT/kernel-onyx.macho.adt"
echo "========================================"
