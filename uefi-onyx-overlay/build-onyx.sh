#!/usr/bin/env bash
# Reproducible one-command build for uefi-onyx (SILICIUM_UEFI.fd + BootShim + RAM/LK images) on NixOS.
set -euo pipefail

ROOT=/home/spring/onyx-unixnu
UEFI="$ROOT/uefi-onyx"
EDK2="$UEFI/Mu_Basecore"
CONF="$ROOT/.edk2-conf"
OUT="$ROOT/out"
TARGET="${1:-DEBUG}"

exec nix-shell "$ROOT/shell.nix" --run "
set -euo pipefail
mkdir -p '$CONF' '$OUT'

if [ ! -x '$EDK2/BaseTools/Source/C/bin/GenFw' ]; then
  make -C '$EDK2/BaseTools/Source/C' -j\$(nproc)
fi

for f in target tools_def build_rule; do
  cp -f '$EDK2/BaseTools/Conf/'\"\${f}\".template '$CONF/'\"\${f}\".txt
done

if git -C '$EDK2' apply --check '$UEFI/patches/0001-merlinx-custom-boot-menu.patch' 2>/dev/null; then
  git -C '$EDK2' apply '$UEFI/patches/0001-merlinx-custom-boot-menu.patch'
fi

export WORKSPACE='$UEFI'
export EDK_TOOLS_PATH='$EDK2/BaseTools'
export CONF_PATH='$CONF'
export PACKAGES_PATH='$UEFI:$UEFI/Platforms/Amazon:$UEFI/Silicon/MediaTek:$UEFI/Silicon/Silicium:$ROOT/UniXNU/package:$ROOT/UniXNU/drivers/DarwinBoot:$EDK2:$UEFI/Common/Mu:$UEFI/Common/Mu_OEM_Sample'
export PATH=\"\$CLANGPDB_BIN:\$EDK_TOOLS_PATH/BinWrappers/PosixLike:\$EDK_TOOLS_PATH/Source/C/bin:\$PATH\"

cd '$UEFI'
build -n \$(nproc) -a AARCH64 -t CLANGPDB -b '$TARGET' \
  -p Platforms/Amazon/onyxPkg/onyx.dsc \
  -D FD_BASE=0x40080000 -D FD_SIZE=0x00300000 -D FD_BLOCKS=0x300 \
  -D ENABLE_SECUREBOOT=0 -D DEVICE_MODEL=onyx \
  -D MEMORY_PROTECTION=TRUE -D SHIP_MODE=FALSE -D BUILDID_STRING=onyx-unixnu

dtc -I dts -O dtb -i '$ROOT/UniXNU-MT8168-common/dts' \
  -o '$UEFI/Resources/DTBs/onyx.dtb' '$ROOT/UniXNU-onyx/dts/onyx.dts'

\"\$CLANGPDB_BIN/clang\" --target=aarch64-none-elf -c \
  -DFD_BASE=0x40080000 -DFD_SIZE=0x300000 -DREQUIRES_KERNEL_HEADER=1 \
  '$UEFI/BootShim/BootShim.S' -o '$OUT/BootShim.o'
\"\$CLANGPDB_BIN/ld.lld\" --image-base=0 -Ttext=0x0 -o '$OUT/BootShim.elf' '$OUT/BootShim.o'
\"\$CLANGPDB_BIN/llvm-objcopy\" -O binary '$OUT/BootShim.elf' '$OUT/BootShim.bin'

cat '$OUT/BootShim.bin' '$UEFI/Build/onyxPkg/${TARGET}_CLANGPDB/FV/SILICIUM_UEFI.fd' > '$OUT/Mu-onyx-ram.bin'
python3 /home/spring/onyx-linux/uboot/mkbootimg-onyx.py \
  '$OUT/Mu-onyx-ram.bin' '$UEFI/Resources/DTBs/onyx.dtb' '$OUT/Mu-onyx-boot.img' 'bootopt=64S3,32N2,64N2'

ls -lh '$UEFI/Build/onyxPkg/${TARGET}_CLANGPDB/FV/SILICIUM_UEFI.fd' '$OUT/Mu-onyx-ram.bin' '$OUT/Mu-onyx-boot.img'
"
