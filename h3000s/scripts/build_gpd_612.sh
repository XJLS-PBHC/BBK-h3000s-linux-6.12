#!/bin/sh
# Build the H3000S (gpd 6.12.121) kernel Image.gz + modules + board DTB and
# combine them into a single Image.gz-dtb for the boot image packer.
#
# Run from anywhere (repo root is derived from this script's location):
#   sh h3000s/scripts/build_gpd_612.sh
# Optional env:
#   H3000S_MODS_ROOT     modules_install output (/tmp/h3000s_mods_v2)
#   H3000S_IMAGE_GZ_DTB  combined Image.gz-dtb (/tmp/gpd_612_Image.gz-dtb)
#   JOBS                 parallel make jobs (12)
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
TOP=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$TOP"

MODS=${H3000S_MODS_ROOT:-/tmp/h3000s_mods_v2}
OUT=${H3000S_IMAGE_GZ_DTB:-/tmp/gpd_612_Image.gz-dtb}
JOBS=${JOBS:-12}

echo "=== BUILD gpd_612 (Linux 6.12.121) in $TOP ==="
make -j"$JOBS" ARCH=arm64 LLVM=1 Image.gz modules mediatek/mt8173-eebbk-h3000s.dtb

echo "=== INSTALL MODULES TO $MODS ==="
rm -rf "$MODS"
mkdir -p "$MODS"
make -j"$JOBS" ARCH=arm64 LLVM=1 INSTALL_MOD_PATH="$MODS" INSTALL_MOD_STRIP=1 modules_install

echo "=== BUILD Image.gz-dtb ==="
cat arch/arm64/boot/Image.gz arch/arm64/boot/dts/mediatek/mt8173-eebbk-h3000s.dtb > "$OUT"
ls -lh "$OUT"
cat include/config/kernel.release
ls -la "$MODS/lib/modules/"
echo "GPD_BUILD_DONE"
