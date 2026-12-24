#!/usr/bin/env bash
set -euo pipefail

# Build Stage 3a prelinked iOS 16.7.16 (20H392) 4 KiB XNU 8796.141.3 kernel + FAT32 UniXNU payload
# for Amazon Fire HD 8 (2020, onyx, MT8168) with:
#   - Mali-G52 MC1 (MT8168 0x13040000, MT6357 VCORE 0.80V invariant)
#   - NativeEmmc on MT8168 microSD MSDC1 (0x11240000 / TOP 0x11C90000 / SPI 24 INTID 56)
#   - NativeLegacyDisplay (800x1280 ARGB8888 GOP) + NativeHidInput (IOHIDDevice)
#   - SoftwareAES + AppleKeyStoreState + RamBlock + ShengPlatformPower (ApplePMGRNub)
#   - Prelinked iOS 16.7.16 (20H392) Apple kexts (APFS, AMFI, Sandbox, IOGPUFamily, IOMobileGraphicsFamily, IOHIDFamily...)

ROOT=/home/spring/onyx-unixnu
TREE="$ROOT/xnu-build"
OUT="$ROOT/out"
TOOLCHAIN="${UNIXNU_TOOLCHAIN:-$ROOT/toolchain}"
CLT="$TOOLCHAIN/CommandLineTools/usr"
XCTOOLCHAIN="$TOOLCHAIN/XcodeDefault.xctoolchain/usr"
FAKEROOT="$TREE/.cache/fakeroot"
IPSW_DIR="$TREE/out/ipsw/20H392"
JOBS="${JOBS:-$(nproc)}"

cd "$TREE"
mkdir -p "$OUT" build/onyx-prelink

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

# OS & board profile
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
export UNIXNU_SOC="$ROOT/UniXNU-MT8168-common"
export UNIXNU_DW_OS_CONFIG="$ROOT/UniXNU-onyx/configs/onyx-iOS16.7.config"
export UNIXNU_UEFI="$ROOT/uefi-onyx"

export PATH="$CLT/bin:$TOOLCHAIN/bin:$TOOLCHAIN/llvm/bin:$PATH"

# Stage 3a prelinked 4 KiB kernel flags (Cortex-A53 ARMv8.0-A: no PAN, no 16K pages)
export XNU_ARM64_16K_PAGES=0
export XNU_NATIVE_PAN=0
export XNU_NATIVE_ARCH_TIMER=1
export XNU_NATIVE_CS_HASH_CACHE=1
export XNU_SOURCE_CORECRYPTO14=1
export XNU_CRYPTO_BOOTSTRAP=prelinked
export XNU_SOURCE_PTHREAD=1
export XNU_ARM_DT_PLATFORM=1
export XNU_ARMCPU=1
export XNU_ARMVIRT_PLATFORM=0
export XNU_NATIVE_AES=1
export XNU_NATIVE_EMMC=1
export XNU_NATIVE_RAM_BLOCK=1
export XNU_NATIVE_MOBILE_DISPLAY=0
export XNU_NATIVE_LEGACY_DISPLAY=1
export XNU_SHENG_PMGR=1
export XNU_TRUST_CACHE_RUNTIME=1
export XNU_OWNER_ROOT_AUDIT=1
export XNU_OWNER_ROOT_TRUST=1
export XNU_OWNER_CACHE_MOUNT=1
export XNU_OWNER_CACHE_STARTUP=1
export XNU_OWNER_CACHE_CARRIER=1
export XNU_OWNER_UNION_SYSTEMOS=1
export XNU_OWNER_CRYPTEX_FILES=0
export XNU_OWNER_BOOT_MANIFEST=1
export XNU_OWNER_DATA_MOUNT=1
export XNU_OWNER_ROOT_VOLUME_UUID="DADD93F8-DBBF-4B17-A1DF-0F11E64172F7"
export XNU_OWNER_CACHE_VOLUME_UUID="96096B28-B6DC-4BC7-9D3A-2632A0FE53F1"
export XNU_OWNER_DATA_VOLUME_UUID="8C87541D-CA80-4176-B6B4-A11FD2984A32"
export XNU_DT_PANIC_REGION=0
export XNU_BOOT_PROGRESS=0
export XNU_EXTRA_LD_ARCHIVES="$TREE/build/onyx-stubs/libOnyxStubs.a -Wl,-force_load,$TREE/build/apple-key-store-state/libAppleKeyStoreState.a -Wl,-force_load,$TREE/build/mali-g52/libMaliG52.a"

SKIP_BUILD=0
if [ "${1:-}" = "--skip-build" ]; then
  SKIP_BUILD=1
fi

if [ "$SKIP_BUILD" = 0 ]; then
if [ ! -f "$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json" ] || \
   [ ! -f "$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/link.filelist" ]; then
  echo "=== [0/6] Bootstrap XNU config & compile records ==="
  XNU_BOOTSTRAP=1 bash scripts/build-xnu-4k-baseline.sh || true
  test -f "$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/iokit/DEVELOPMENT/IOPlatformExpert.cpo.json"
  test -f "$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/link.filelist"
fi
echo "=== [1/6] Prepare storage ABI headers ==="
python3 scripts/prepare-storage-headers.py

echo "=== [2/6] Build all onyx Stage 3a kernel driver archives ==="
python3 scripts/build-corecrypto-14.py
python3 scripts/build-corecrypto-14.py --namespace
python3 scripts/build-arm-driver.py ArmDTPlatform
python3 scripts/build-arm-driver.py ArmCpu
python3 scripts/build-arm-driver.py NativeAES
python3 scripts/build-software-aes-bindings.py
python3 scripts/build-arm-driver.py AppleKeyStoreState
python3 scripts/build-arm-driver.py NativeEmmc
python3 scripts/build-native-emmc-bindings.py
python3 scripts/build-arm-driver.py RamBlock
python3 scripts/build-libpthread-kernel.py
python3 scripts/build-onyx-stubs.py
python3 scripts/build-merlinx-platform-power.py
python3 scripts/build-mali-g52.py --m2-writes --m3-writes --m4-writes --m6-writes
python3 scripts/build-onyx-legacy-display.py

echo "=== [3/6] Relink XNU 4 KiB kernel with Stage 3a archives ==="
rm -f "$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837.unstripped" \
      "$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837"
XNU_BOOTSTRAP=0 bash scripts/build-xnu-4k-baseline.sh
fi

KERNEL_RAW="$TREE/build/xnu/ios-obj/DEVELOPMENT_ARM64_BCM2837/mach.development.bcm2837.unstripped"
test -f "$KERNEL_RAW"
echo "Linked native kernel: $KERNEL_RAW ($(stat -c%s "$KERNEL_RAW") bytes)"

echo "=== [4/6] Prelink iOS 16.7.16 (20H392) Apple kexts ==="
PRELINKED="$TREE/build/onyx-prelink/kernel.macho"
rm -f "$PRELINKED" "$PRELINKED.json"
python3 scripts/emit-prelink-merlinx.py \
  --kernel "$KERNEL_RAW" \
  --prelinked "$IPSW_DIR/kernelcache.decompressed" \
  --output "$PRELINKED" \
  --slide=-0x1000000 \
  --early-security-init com.apple.driver.AppleMobileFileIntegrity=0xfffffff005704320 \
  --root com.apple.AppleFSCompression.AppleFSCompressionTypeZlib \
  --root com.apple.driver.AppleARMPlatform \
  --root com.apple.driver.AppleEffaceableStorage \
  --root com.apple.driver.AppleMobileFileIntegrity \
  --root com.apple.driver.ApplePMGR \
  --root com.apple.filesystems.apfs \
  --root com.apple.iokit.CoreAnalyticsFamily \
  --root com.apple.iokit.IOCryptoAcceleratorFamily \
  --root com.apple.iokit.IOGPUFamily \
  --root com.apple.iokit.IOMobileGraphicsFamily \
  --root com.apple.iokit.IOReportFamily \
  --root com.apple.iokit.IOStorageFamily \
  --root com.apple.iokit.IOSurface \
  --root com.apple.kec.corecrypto \
  --root com.apple.kext.AppleMatch \
  --root com.apple.kext.CoreTrust \
  --root com.apple.security.AppleImage4 \
  --root com.apple.security.sandbox \
  --root com.apple.iokit.IOHIDFamily

echo "Prelinked kernel: $PRELINKED ($(stat -c%s "$PRELINKED") bytes)"

echo "=== [5/6] Bundle 20H392 TrustCaches, patch panic screen, generate iPhone10,6 ADT ==="
STAGE="$TREE/build/onyx-prelink/stage"
rm -rf "$STAGE"
mkdir -p "$STAGE/EFI/UniXNU/Payloads"
cp "$PRELINKED" "$STAGE/EFI/UniXNU/Payloads/kernel.macho"

python3 scripts/bundle-ipsw-trust.py \
  "$STAGE/EFI/UniXNU/Payloads/kernel.macho.trustcache" \
  "$IPSW_DIR/087-86698-044.dmg.trustcache" \
  "$IPSW_DIR/087-86593-047.dmg.trustcache"

GPU_ADDON="${UNIXNU_GPU_ADDON:-$OUT/mali-gpu-ios16.addon}"
GPU_TRUST_JSON="${UNIXNU_GPU_TRUST_JSON:-$OUT/mali-target-trust.json}"
GPU_ARG=""
ADT_EXTRA=()
SIZE_MIB=64
if [ -f "$GPU_ADDON" ] && [ -f "$GPU_TRUST_JSON" ]; then
  cp "$GPU_ADDON" "$STAGE/EFI/UniXNU/Payloads/kernel.macho.gpuaddon"
  mapfile -t GPU_HASHES < <(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print("\n".join(d.values()))' "$GPU_TRUST_JSON")
  python3 scripts/trust-append-module.py \
    "$STAGE/EFI/UniXNU/Payloads/kernel.macho.trustcache" \
    "$STAGE/EFI/UniXNU/Payloads/kernel.macho.trustcache" \
    "${GPU_HASHES[@]}"
  ADT_EXTRA+=(--gpu-addon)
  GPU_ARG=" sheng-gpu-addon=1"
  SIZE_MIB=80
  echo "Included MaliMetal GPU addon: $GPU_ADDON ($(stat -c%s "$GPU_ADDON") bytes, ${#GPU_HASHES[@]} CDHashes)"
fi

# Keep CommandLine well below XNU ARM64 BOOT_LINE_LENGTH (608 bytes including NUL).
# vm_compressor=2 is set in ADT /defaults/kern.vm_compressor instead of consuming boot-args space.
KERNEL_ARGS_COMMON="-no_slto_panic validation_disables=0x10 dk=0 sheng-pmgr=2 sheng-aks=1 native-emmc-root=1 offline-mobile-graphics-load=1 offline-mobile-graphics-client=1 offline-legacy-register=1 offline-legacy-gop=1 offline-legacy-unit-scale=2 offline-legacy-pm=1 offline-legacy-phase=4 offline-legacy-transfer=1 offline-legacy-validate=1 offline-legacy-cpu-present=1 vsync=60 vsync-fixed=1 sheng-no-lc=1 launchd_unsecure_cache=1 ignition_level=1 wdt=-1 sheng-touch-hid=1 smp=1 armcpu-edge=1 armcpu-self-ipi=1 jfloor=128 cs-lazy=1 boot-payload-release=1"
KERNEL_ARGS_BASE="debug=0x144 ${KERNEL_ARGS_COMMON}"
KERNEL_ARGS="${KERNEL_ARGS_BASE}${GPU_ARG}"
KERNEL_ARGS_DIAG="-v debug=0x14e ${KERNEL_ARGS_COMMON}${GPU_ARG}"

if PATH="${CLANG_BIN}:$PATH" python3 scripts/patch-xnu-entry-probe.py \
    "$STAGE/EFI/UniXNU/Payloads/kernel.macho" --panic-screen --no-reset; then
  echo "Entry probe + panic screen patched cleanly."
else
  echo "WARNING: patch-xnu-entry-probe.py skipped." >&2
fi

DATA_SEED="$OUT/data-seed-4g/data-linux.dbr"
if [ ! -f "$DATA_SEED" ]; then
  DATA_SEED="$OUT/data-seed/data-linux.dbr"
fi
INITRD_LINE=""
if [ -f "$DATA_SEED" ]; then
  cp "$DATA_SEED" "$STAGE/EFI/UniXNU/Payloads/scratch-data.img"
  ADT_EXTRA+=(--packed-data-ramdisk)
  INITRD_LINE='initrd = "Payloads/scratch-data.img"'
  echo "Included packed Data ramdisk seed: $DATA_SEED ($(stat -c%s "$DATA_SEED") bytes)"
fi

UNIQUE_CHIP_ID="${UNIXNU_UNIQUE_CHIP_ID:-0000816800000001}"
python3 "$ROOT/UniXNU-onyx/scripts/make-onyx-adt.py" \
  --output "$STAGE/EFI/UniXNU/Payloads/kernel.macho.adt" \
  --dram-size 0x80000000 \
  --owned-memory-size 0x6E000000 \
  --owned-memory-excluded-ranges 64 \
  --cpu-regs 0,1,2,3 \
  --psci-method smc \
  --iphone-identity \
  --chip-id 0x8015 \
  --unique-chip-id "$UNIQUE_CHIP_ID" \
  --trust-cache \
  --root-match-volume-uuid DADD93F8-DBBF-4B17-A1DF-0F11E64172F7 \
  --text-fixup dyld_shared_cache_arm64.03,4d2d170,89d64039,09008052 \
  --text-fixup dyld_shared_cache_arm64.03,4d2f06c,c8d64039,08008052 \
  --text-fixup dyld_shared_cache_arm64.03,2d294f0,001544f9,001944f9 \
  "${ADT_EXTRA[@]}"

cat > "$STAGE/EFI/UniXNU/unixnu.toml" <<EOF
version = 1
[boot]
timeout = 3
default = "xnu"
[kits]
autoload = false
[[entry]]
id = "xnu"
title = "iOS 16.7 (Mali GPU)"
type = "xnu"
path = "Payloads/kernel.macho"
${INITRD_LINE}
args = "$KERNEL_ARGS mali-pm=0"
[[entry]]
id = "xnu-osd"
title = "iOS 16.7 (Mali GPU + OSD)"
type = "xnu"
path = "Payloads/kernel.macho"
${INITRD_LINE}
args = "$KERNEL_ARGS mali-pm=0 mali-osd=1"
[[entry]]
id = "xnu-diag"
title = "iOS 16.7 (Mali GPU diag)"
type = "xnu"
path = "Payloads/kernel.macho"
${INITRD_LINE}
args = "$KERNEL_ARGS_DIAG mali-pm=0 onyx-dblbuf=0 mali-osd=1"
[[entry]]
id = "xnu-cpu"
title = "iOS 16.7 (CPU Fast)"
type = "xnu"
path = "Payloads/kernel.macho"
${INITRD_LINE}
args = "$KERNEL_ARGS_BASE"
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

python3 - "$STAGE/EFI/UniXNU/unixnu.toml" <<'PY'
import re, sys
t = open(sys.argv[1]).read()
for m in re.finditer(r'args = "([^"]+)"', t):
    s = m.group(1)
    print(f"unixnu.toml args len={len(s)}/607: ...{s[-48:]}")
    if len(s) >= 607:
        raise SystemExit(f"ERROR: boot args length {len(s)} exceeds XNU ARM64 BOOT_LINE_LENGTH (608)!")
PY

echo "=== [6/6] Pack FAT32 payload image (${SIZE_MIB} MiB) ==="
PAYLOAD="$OUT/payload-onyx-prelink.img"
rm -f "$PAYLOAD"
SECTORS=$((SIZE_MIB * 2048))
MTOOLS_SKIP_CHECK=1 TZ=UTC mformat -C -F -T "$SECTORS" -v ONYX -N 53484e47 -i "$PAYLOAD" ::
MTOOLS_SKIP_CHECK=1 TZ=UTC mcopy -i "$PAYLOAD" -s -Q -m "$STAGE/EFI" ::/

cp "$STAGE/EFI/UniXNU/Payloads/kernel.macho" "$OUT/kernel-onyx-prelink.macho"
cp "$STAGE/EFI/UniXNU/Payloads/kernel.macho.adt" "$OUT/kernel-onyx-prelink.macho.adt"
cp "$STAGE/EFI/UniXNU/Payloads/kernel.macho.trustcache" "$OUT/kernel-onyx-prelink.macho.trustcache"

echo "========================================"
echo "STAGE 3a PRELINKED PAYLOAD READY: $PAYLOAD"
ls -lh "$PAYLOAD" "$OUT/kernel-onyx-prelink.macho"*
echo "========================================"
