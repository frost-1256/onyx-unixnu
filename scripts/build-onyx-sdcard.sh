#!/usr/bin/env bash
set -euo pipefail

# Write a complete, non-destructive UniXNU iOS 16.7.16 (20H392) bootable layout to a microSD card
# (or a standalone .img file) for Amazon Fire HD 8 (2020, onyx, MT8168) Mainline U-Boot.
#
# Partition layout (GPT, 512-byte sectors):
#   Partition 1 (LBA 2048..526335, 256 MiB, FAT32, GPT name "pmos_root"):
#     /boot/extlinux/extlinux.conf
#     /boot/Mu-onyx-ram.bin
#     /boot/onyx.dtb
#     /boot/payload-onyx-prelink.img
#   Partition 2 (LBA 526336..end, raw, GPT name "ios_root"):
#     SHNGROOT manifest + iOS 16.7.16 (20H392) OS + Cryptex1,SystemOS
#
# Usage:
#   build-onyx-sdcard.sh /dev/sdX          # write directly to microSD card (asks confirmation)
#   build-onyx-sdcard.sh /path/to/sd.img   # create standalone flashable disk image file

ROOT=/home/spring/onyx-unixnu
OUT="$ROOT/out"
UEFI_BIN="$OUT/Mu-onyx-ram.bin"
DTB="$ROOT/uefi-onyx/Resources/DTBs/onyx.dtb"
PAYLOAD="$OUT/payload-onyx-prelink.img"
USERDATA="$OUT/userdata-root-20H392.img"

TARGET="${1:?usage: $0 </dev/sdX | /path/to/onyx-ios16-sdcard.img>}"

for f in "$UEFI_BIN" "$DTB" "$PAYLOAD" "$USERDATA"; do
  if [ ! -f "$f" ]; then
    echo "ERROR: missing required file: $f" >&2
    exit 1
  fi
done

BOOT_START_LBA=2048
BOOT_SECTORS=$((256 * 2048))           # 524,288 sectors = 256 MiB
USERDATA_START_LBA=526336              # EXACT match to CONFIG_XNU_DW_NATIVEEMMC_USERDATA_LBA!
USERDATA_BYTES=$(stat -c%s "$USERDATA")
USERDATA_SECTORS=$(((USERDATA_BYTES + 511) / 512))
TOTAL_SECTORS=$((USERDATA_START_LBA + USERDATA_SECTORS + 2048))

# Build 256 MiB FAT32 boot partition image in userspace with mtools
BOOT_IMG="$OUT/boot-part-pmos_root.fat32"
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

echo "=== Boot partition FAT32 prepared ($BOOT_IMG) ==="
MTOOLS_SKIP_CHECK=1 mdir -i "$BOOT_IMG" ::/boot ::/boot/extlinux

if [ -b "$TARGET" ]; then
  echo "WARNING: About to partition and overwrite block device: $TARGET"
  lsblk "$TARGET"
  read -r -p "Type YES to continue: " ans
  [ "$ans" = "YES" ] || { echo "Aborted."; exit 1; }
  sfdisk "$TARGET" <<EOF
label: gpt
start=$BOOT_START_LBA, size=$BOOT_SECTORS, type=EBD0A0A2-B9E5-4433-87C0-68B6B72699C7, name="pmos_root"
start=$USERDATA_START_LBA, size=$USERDATA_SECTORS, type=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name="ios_root"
EOF
  dd if="$BOOT_IMG" of="$TARGET" bs=1M seek=1 conv=notrunc status=progress
  dd if="$USERDATA" of="$TARGET" bs=1M seek=257 conv=notrunc status=progress
  sync
  echo "DONE: microSD card $TARGET is ready to insert into onyx and boot via U-Boot SD boot!"
else
  echo "=== Creating standalone GPT microSD image: $TARGET ($((TOTAL_SECTORS / 2048)) MiB) ==="
  truncate -s $((TOTAL_SECTORS * 512)) "$TARGET"
  sfdisk "$TARGET" <<EOF
label: gpt
start=$BOOT_START_LBA, size=$BOOT_SECTORS, type=EBD0A0A2-B9E5-4433-87C0-68B6B72699C7, name="pmos_root"
start=$USERDATA_START_LBA, size=$USERDATA_SECTORS, type=0FC63DAF-8483-4772-8E79-3D69D8477DE4, name="ios_root"
EOF
  dd if="$BOOT_IMG" of="$TARGET" bs=512 seek="$BOOT_START_LBA" conv=notrunc status=none
  dd if="$USERDATA" of="$TARGET" bs=1M seek=$((USERDATA_START_LBA / 2048)) conv=notrunc status=progress
  echo "DONE: Flashable microSD image ready: $TARGET"
fi
