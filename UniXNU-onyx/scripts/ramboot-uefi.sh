#!/usr/bin/env bash
# Non-destructive RAM boot of uefi-onyx via Amazon onyx U-Boot fastboot (18d1:4ee0).
# Usage: ramboot-uefi.sh <Mu-onyx-ram.bin> [onyx.dtb] [payload-fat32.img]
#
# Does NOT flash eMMC! Staging goes into RAM and boots once via U-Boot `booti`.
# Load address 0x41000000 avoids any overlap with BootShim's FD_BASE (0x40080000)
# and STAGE_ADDR (0x403F0000).
#
# When [payload-fat32.img] is provided, we stage it at 0x55000000, pre-patch
# /chosen/linux,initrd-{start,end} into a temporary padded copy of [onyx.dtb]
# on the host, disable U-Boot FDT/initrd relocation (fdt_high/initrd_high = ~0),
# and boot with `booti 0x41000000 - 0x47c00000` so OnyxBootMemoryDxe always gets
# the exact DTB and initrd physical addresses.
set -euo pipefail

BIN="${1:?usage: $0 <uefi-bootshim-fd.bin> [dtb] [initrd-fat.img]}"
DTB="${2:-}"
INITRD="${3:-}"

RD_BASE=$((0x55000000))
STAGE_DTB="$DTB"
TMP_DTB=""
cleanup() {
  [ -n "$TMP_DTB" ] && rm -f "$TMP_DTB"
}
trap cleanup EXIT

if [ -n "$INITRD" ]; then
  if [ -z "$DTB" ]; then
    echo "ERROR: DTB must be provided when booting with an initrd payload" >&2
    exit 1
  fi
  RD_BYTES=$(stat -c%s "$INITRD")
  RD_SIZE=$(printf 0x%x "$RD_BYTES")
  RD_END=$(printf 0x%x $((RD_BASE + RD_BYTES)))
  TMP_DTB=$(mktemp /tmp/onyx-ramboot-XXXXXX.dtb)
  dtc -I dtb -O dtb -p 4096 -o "$TMP_DTB" "$DTB" 2>/dev/null
  fdtput -t u "$TMP_DTB" /chosen linux,initrd-start "$RD_BASE"
  fdtput -t u "$TMP_DTB" /chosen linux,initrd-end "$((RD_BASE + RD_BYTES))"
  echo "Pre-patched DTB /chosen: initrd 0x55000000..$RD_END ($RD_BYTES bytes)"
  STAGE_DTB="$TMP_DTB"
fi

echo "Waiting for onyx U-Boot fastboot (18d1:4ee0)..."
s=$(date +%s)
until grep -lq 4ee0 /sys/bus/usb/devices/*/idProduct 2>/dev/null; do
  [ $(($(date +%s) - s)) -lt 600 ] || { echo "Timed out waiting for U-Boot fastboot"; exit 1; }
  sleep 1
done
sleep 1
echo "Found U-Boot fastboot!"

run() {
  echo "> $1"
  timeout 20 fastboot oem run:"$1"
}

# Stage UEFI (BootShim + SILICIUM_UEFI.fd) to 0x41000000 (copy from fastboot buffer 0x60400000)
SIZE=$(printf 0x%x "$(stat -c%s "$BIN")")
fastboot stage "$BIN"
run "cp.b 0x60400000 0x41000000 $SIZE"

FDT_ADDR='${fdtcontroladdr}'
if [ -n "$STAGE_DTB" ]; then
  DTB_SIZE=$(printf 0x%x "$(stat -c%s "$STAGE_DTB")")
  fastboot stage "$STAGE_DTB"
  run "cp.b 0x60400000 0x47c00000 $DTB_SIZE"
  FDT_ADDR="0x47c00000"
fi

if [ -n "$INITRD" ]; then
  fastboot stage "$INITRD"
  run "cp.b 0x60400000 0x55000000 $RD_SIZE"
fi

# Prevent U-Boot from relocating FDT or initrd above 0xB4E00000 (TEE carveout)
run "setenv fdt_high 0xffffffffffffffff"
run "setenv initrd_high 0xffffffffffffffff"

echo "> booti 0x41000000 - $FDT_ADDR"
timeout 6 fastboot oem run:"booti 0x41000000 - $FDT_ADDR" || true
echo "Boot command sent!"
