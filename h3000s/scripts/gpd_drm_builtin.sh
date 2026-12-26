#!/bin/sh
# Switch the H3000S gpd 6.12.121 .config to built-in MediaTek DRM (display).
# Why: with DRM/DRM_MEDIATEK=m the panel stayed dark after probing (the DRM
# drivers were probed too late for the panel/LK state). Built-in works.
# Run this BEFORE build_gpd_612.sh (config is NOT tracked by git upstream).
set -e
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
TOP=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$TOP"

scripts/config --enable DRM
scripts/config --enable DRM_MEDIATEK
scripts/config --enable MTK_MMSYS
scripts/config --enable MTK_CMDQ
scripts/config --enable PHY_MTK_MIPI_DSI
scripts/config --enable DRM_PANEL_BOE_NT35523
scripts/config --disable DRM_MEDIATEK_DP
scripts/config --disable DRM_MEDIATEK_HDMI
make ARCH=arm64 LLVM=1 olddefconfig >/tmp/gpd_olddefconfig.log 2>&1

grep -E '^CONFIG_(DRM|DRM_MEDIATEK|DRM_KMS_HELPER|DRM_DISPLAY_HELPER|DRM_GEM_DMA_HELPER|DRM_GEM_SHMEM_HELPER|MTK_MMSYS|MTK_CMDQ|MTK_CMDQ_MBOX|PHY_MTK_MIPI_DSI|DRM_PANEL_BOE_NT35523|DRM_MEDIATEK_DP|DRM_MEDIATEK_HDMI)=' .config
echo CONFIG_CHANGE_DONE
