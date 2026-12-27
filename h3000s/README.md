# H3000S (BBK S3 Pro) Linux 6.12 bring-up notes

Unofficial bring-up notes for the BBK S3 Pro (**H3000S**, MediaTek MT8173).
This is not affiliated with BBK / MediaTek / GPD.

## Branches in this fork

| Branch | Base | Contents |
|---|---|---|
| `xdplus-612-upstream12` | `gpd-xdplus/linux-6.12` @ `07ca610fd` (Linux 6.12.121) | +4 H3000S commits (display, DTS/config, TEE stack fix) |
| `h3000s-ack16-6.12` | Android Common Kernel 6.12.97 snapshot (`f95350d9b`) | self-contained 9-commit snapshot: root `3704c8f5f` + 8 H3000S commits |

The ACK branch was re-rooted (a shallow clone could not be pushed to GitHub:
the shallow boundary's parent object was missing). Its tree is the ACK 6.12.97
tree plus the H3000S changes; commit hashes differ from the original ACK branch.
It has no shared git ancestry with `xdplus-612-upstream12` (GitHub will show
the whole gpd history as "behind" — expected). Do not open a PR from it into gpd.

## What was changed (gpd 6.12.121, 4 commits)

- `3626e2012` Linux 6.12.121 Alpine minimal bring-up (USB CDC-ACM shell verified)
- `a7bf6ed9f` Dual-DSI display bring-up & quiesce LK OVL/RDMA
- `089e60664` SUR_ALFA, Dual-DSI/UFOE reset, 8250, VPU SRAM, A53 cap=440, Wi-Fi DTS backport from ack_612
- `743bede57` TEE call slot stack placement fix for arm64 VMAP_STACK

25 files changed, +3419 / -90 lines: board DTS (`mt8173-eebbk-h3000s.dts`),
new panel driver (`panel-boe-nt35523.c`), DRM/DSI/OVL/RDMA changes, PSCI
(`mt8173-cpu-psci.c`), ramlog, 8250 early console, TEE stack placement,
config fragment (`arch/arm64/configs/h3000s_alpine_mvp_defconfig`), etc.

## Build notes

The final build config and scripts are included: [`configs/config-gpd-6.12.121-final`](configs/config-gpd-6.12.121-final)
and [`scripts/README.md`](scripts/README.md) (kernel build, DRM/WEXT config steps,
and the Alpine boot/initrd packer).

Toolchain: `ARCH=arm64 LLVM=1` (clang/lld). Example:

```sh
make -j12 ARCH=arm64 LLVM=1 Image.gz modules mediatek/mt8173-eebbk-h3000s.dtb
cat arch/arm64/boot/Image.gz arch/arm64/boot/dts/mediatek/mt8173-eebbk-h3000s.dtb > Image.gz-dtb
```

Final gpd build config (`.config` is git-ignored upstream) differs from the
in-tree defconfig in a few runtime-critical points:

- DRM is built-in, not a module: `CONFIG_DRM=y`, `CONFIG_DRM_MEDIATEK=y`,
  `CONFIG_MTK_MMSYS=y`, `CONFIG_MTK_CMDQ=y`, `CONFIG_PHY_MTK_MIPI_DSI=y`,
  `CONFIG_DRM_PANEL_BOE_NT35523=y`; `CONFIG_DRM_MEDIATEK_DP` and
  `CONFIG_DRM_MEDIATEK_HDMI` disabled. (Module DRM gave a dark panel.)
- `CONFIG_CFG80211_WEXT=y` (selects `CONFIG_WEXT_CORE=y`, `WEXT_PROC=y`) —
  required by the out-of-tree MT6630 `wlan_drv_gen3.ko` (it references
  `wireless_send_event`).

Kernel release used: `6.12.121-g743bede5789b`.

## Out-of-tree WiFi (MT6630)

The MT6630 WiFi stack (`wmt_drv.ko`, `wlan_drv_gen3.ko`,
`wmt_chrdev_wifi.ko`, `vendor_syms.ko`) is built out-of-tree and is **not**
included in this kernel-tree repository. It is based on Motorola Mobility's
connectivity kernel-module repos — see [`CREDITS_WiFi.md`](CREDITS_WiFi.md).

## Mesa PowerVR Vulkan driver (Android 16 GSI)

The Android 16 side uses a patched Mesa 26.3.2 PowerVR Vulkan driver
(`libvulkan_powervr_mesa.so` / deployed as `/vendor/lib64/hw/vulkan.powervr.so`).
The last deployed build was a "window FBCDC" build; details are in
[`MESA_FBCDC_WINDOW_CHANGES.md`](MESA_FBCDC_WINDOW_CHANGES.md).
The Mesa binaries and full source tree are not stored in this repository;
the complete MIT-licensed patch series against upstream `mesa-26.3.2` and
its matching gralloc patch are archived under [`mesa-pvr/`](mesa-pvr/README.md).

## License

Linux kernel and ACK parts are under their upstream licenses (predominantly
GPL-2.0). Modifications are distributed under the same licenses. Keep all
copyright/license headers. This documentation is provided as-is, without
warranty.
