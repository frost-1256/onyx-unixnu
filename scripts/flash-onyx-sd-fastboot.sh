#!/usr/bin/env bash
set -euo pipefail

# Flash UniXNU iOS 16.7.16 (20H392) directly to a microSD card inserted in amazon-onyx
# via Mainline U-Boot fastboot (CONFIG_FASTBOOT_FLASH_MMC_DEV=1 = microSD ONLY; eMMC mmc0 is NEVER touched).
#
# Usage:
#   flash-onyx-sd-fastboot.sh [--boot-only] [--auto-boot]
#     --boot-only : Only update pmos_root (boot partition: UEFI + DTB + kernel payload), skip ios_root
#     --auto-boot : Run `run boot_sd` immediately after flashing completes

ROOT=/home/spring/onyx-unixnu
OUT="$ROOT/out"
UEFI_BIN="$OUT/Mu-onyx-ram.bin"
DTB="$ROOT/uefi-onyx/Resources/DTBs/onyx.dtb"
PAYLOAD="$OUT/payload-onyx-prelink.img"
USERDATA="$OUT/userdata-root-20H392.img"
BOOT_IMG="$OUT/boot-part-pmos_root.fat32"

BOOT_ONLY=0
AUTO_BOOT=0
for arg in "$@"; do
  case "$arg" in
    --boot-only) BOOT_ONLY=1 ;;
    --auto-boot) AUTO_BOOT=1 ;;
    *) echo "Unknown arg: $arg" >&2; exit 1 ;;
  esac
done

for f in "$UEFI_BIN" "$DTB" "$PAYLOAD"; do
  [ -f "$f" ] || { echo "ERROR: missing $f" >&2; exit 1; }
done
if [ "$BOOT_ONLY" = 0 ] && [ ! -f "$USERDATA" ]; then
  echo "ERROR: missing $USERDATA (run build-onyx-userdata.py first)" >&2
  exit 1
fi

echo "=== [1/4] Building 256 MiB FAT32 pmos_root boot image ==="
BOOT_SECTORS=$((256 * 2048))
rm -f "$BOOT_IMG"
MTOOLS_SKIP_CHECK=1 TZ=UTC mformat -C -F -T "$BOOT_SECTORS" -v ONYXBOOT -i "$BOOT_IMG" ::
MTOOLS_SKIP_CHECK=1 TZ=UTC mmd -i "$BOOT_IMG" ::/boot ::/boot/extlinux

EXTLINUX=$(mktemp /tmp/onyx-extlinux-XXXXXX.conf)
trap 'rm -f "$EXTLINUX"' EXIT
cat > "$EXTLINUX" <<'EOF'
default onyx-ios16
timeout 10
label onyx-ios16
	menu label UniXNU iOS 16.7.16 (onyx)
	kernel /boot/Mu-onyx-ram.bin
	fdt /boot/onyx.dtb
	initrd /boot/payload-onyx-prelink.img
EOF

MTOOLS_SKIP_CHECK=1 TZ=UTC mcopy -i "$BOOT_IMG" "$EXTLINUX" ::/boot/extlinux/extlinux.conf
MTOOLS_SKIP_CHECK=1 TZ=UTC mcopy -i "$BOOT_IMG" "$UEFI_BIN" ::/boot/Mu-onyx-ram.bin
MTOOLS_SKIP_CHECK=1 TZ=UTC mcopy -i "$BOOT_IMG" "$DTB" ::/boot/onyx.dtb
MTOOLS_SKIP_CHECK=1 TZ=UTC mcopy -i "$BOOT_IMG" "$PAYLOAD" ::/boot/payload-onyx-prelink.img
MTOOLS_SKIP_CHECK=1 mdir -i "$BOOT_IMG" ::/boot ::/boot/extlinux

echo "=== [2/4] Waiting for onyx U-Boot fastboot (18d1:4ee0) ==="
s=$(date +%s)
until grep -lq 4ee0 /sys/bus/usb/devices/*/idProduct 2>/dev/null; do
  [ $(($(date +%s) - s)) -lt 300 ] || { echo "Timed out waiting for U-Boot fastboot" >&2; exit 1; }
  sleep 1
done
sleep 1

run_uboot() {
  echo "> $1"
  timeout 30 fastboot oem run:"$1"
}

echo "=== [3/4] Initializing microSD (mmc 1) and verifying GPT ==="
run_uboot "mmc dev 1"
run_uboot "mmc info"

if [ "$BOOT_ONLY" = 0 ]; then
  # Explicit UUIDs so gpt write works even without CONFIG_RANDOM_UUID.
  # pmos_root: LBA 2048..526335 (256 MiB)
  # ios_root : LBA 526336..end  (exact match to CONFIG_XNU_DW_NATIVEEMMC_USERDATA_LBA=526336!)
  GPT_SPEC='uuid_disk=4f4e5958-8168-4000-8000-000000000000;name=pmos_root,start=1MiB,size=256MiB,uuid=4f4e5958-8168-4000-8000-000000000001;name=ios_root,start=257MiB,size=-,uuid=4f4e5958-8168-4000-8000-000000000002'
  run_uboot "setenv onyx_gpt \"$GPT_SPEC\""
  run_uboot 'gpt write mmc 1 ${onyx_gpt}'
  run_uboot "part list mmc 1"
fi

echo "=== [4/4] Flashing microSD via fastboot (mmc 1 ONLY, -S 200M sparse chunks) ==="
fastboot -S 200M flash pmos_root "$BOOT_IMG"

if [ "$BOOT_ONLY" = 0 ]; then
  fastboot -S 200M flash ios_root "$USERDATA"
fi

echo "========================================"
echo "microSD FLASH COMPLETE!"
echo "========================================"

if [ "$AUTO_BOOT" = 1 ]; then
  echo "Booting UniXNU iOS 16.7.16 from microSD..."
  timeout 10 fastboot oem run:"run boot_sd" || true
else
  echo "Boot with: fastboot oem run:\"run boot_sd\"  (or choose SD boot in onyxmenu!)"
fi
