# BBK S3 Pro (H3000S) — Linux 6.12

Unofficial Linux 6.12 kernel bring-up and Android 16 GSI support notes for the
**BBK S3 Pro (H3000S)** tablet (MediaTek **MT8173**, PowerVR Rogue **GX6250**,
1536×2048 dual-DSI BOE NT35523 panel, MT6630 Wi-Fi).

> This project is unofficial and not affiliated with BBK, MediaTek,
> Imagination Technologies, Mesa3D, or GPD. Provided as-is without warranty.

## Branches

| Branch | Base | Status / Notes |
| --- | --- | --- |
| [`H3000S-Linux6.12`](https://github.com/XJLS-PBHC/BBK-h3000s-linux-6.12/tree/H3000S-Linux6.12) *(default)* | [`gpd-xdplus/linux-6.12`](https://github.com/gpd-xdplus/linux-6.12) (`07ca610fd`, Linux 6.12.121) | Mainline-style Alpine Linux 6.12.121 bring-up: dual-DSI display, SUR_ALFA, VPU/MDP SRAM, 8250 earlycon, TEE `VMAP_STACK` fix, A53 capacity tuning, Wi-Fi DTS, configs, scripts, and Mesa patches. |
| [`h3000s-ack16-6.12`](https://github.com/XJLS-PBHC/BBK-h3000s-linux-6.12/tree/h3000s-ack16-6.12) | Android Common Kernel 6.12.97 snapshot (`f95350d9b`) | Self-contained 9-commit snapshot for Android 16 GSI (`6.12.97-4k-h3000s`). No shared git ancestry with `H3000S-Linux6.12`. |

For detailed upstream Linux kernel documentation, see the original [`README`](README).

## What's Inside `h3000s/`

- **[`h3000s/HANDOVER.md`](h3000s/HANDOVER.md)** — **Full Chinese handover guide** (repositories, hardware/boot specs, 6.12 fixes, Mesa 26.3.2 summary, ChromeOS `img-rogue` 1.7 vs 1.10 ABI comparison, and recommended next steps).
- **[`h3000s/README.md`](h3000s/README.md)** — Kernel commit summary, build notes, and critical config options (built-in DRM, `CONFIG_CFG80211_WEXT=y`).
- **[`h3000s/configs/`](h3000s/configs/)** — Final kernel config (`config-gpd-6.12.121-final`).
- **[`h3000s/scripts/`](h3000s/scripts/README.md)** — Build helpers and Alpine Linux boot/initrd packaging scripts (`mk_alpine_boot_v2.py`, `build_gpd_612.sh`, etc.).
- **[`h3000s/mesa-pvr/`](h3000s/mesa-pvr/README.md)** — Complete MIT-licensed **Mesa 26.3.2 PowerVR (`pvr`)** patch series (`0001` + `0002`), reference window-FBCDC delta (`0003`), matching H3000S gralloc/mapper patch (`h3000s-gralloc-window-fbcdc.patch`), and `LICENSE-MESA-MIT.txt`.
- **[`h3000s/MESA_FBCDC_WINDOW_CHANGES.md`](h3000s/MESA_FBCDC_WINDOW_CHANGES.md)** — Notes on the window-FBCDC (`H3_FBCDC_MOD = 0x50000001`) experiment and verification.
- **[`h3000s/CREDITS_WiFi.md`](h3000s/CREDITS_WiFi.md)** — Source origins and credits for the out-of-tree MT6630 Wi-Fi modules (`wmt_drv.ko`, `wlan_drv_gen3.ko`, `wmt_chrdev_wifi.ko`, `vendor_syms.ko`).

## Key Hardware Bring-up Highlights

- **Display**: Dual-DSI BOE `nt35523` panel (`1536×2048 @ 32bpp`), LK OVL/RDMA quiesce, UFOE/DSI reset fixes, and MT8173 `SUR_ALFA` premultiplied alpha blending in OVL.
- **GPU (Android 16 GSI)**: Patched Mesa 26.3.2 `pvr` Vulkan driver — FBCDC v2 (`DIRECT_8X8`), `pco` constant 2D `lod_bias` → `shared_lod` optimization, empty-submit sync fix, 64 MB / 160 MB BO caches, and Android window-FBCDC support.
- **Platform**: `VMAP_STACK` fix for TEE call slots, MDP/VPU SPM MD32 SRAM power fix, A53 `capacity-dmips-mhz = <440>` EAS tuning, MT6630 `mmc3` / `connectivity-combo` DTS nodes, 8250 early console, and PowerVR firmware/DRM bring-up under Alpine Linux 6.12.121.

## Quick Start

### Build `H3000S-Linux6.12` (Alpine Linux 6.12.121)

```sh
cp h3000s/configs/config-gpd-6.12.121-final .config
make -j$(nproc) ARCH=arm64 LLVM=1 Image.gz modules mediatek/mt8173-eebbk-h3000s.dtb
cat arch/arm64/boot/Image.gz arch/arm64/boot/dts/mediatek/mt8173-eebbk-h3000s.dtb > Image.gz-dtb
```

See [`h3000s/scripts/README.md`](h3000s/scripts/README.md) for packaging the boot image.

### Apply Mesa 26.3.2 PowerVR patches

```sh
tar -xJf mesa-26.3.2.tar.xz
cd mesa-26.3.2
patch -p1 < /path/to/h3000s/mesa-pvr/0001-mesa-26.3.2-h3000s-android-common.patch
patch -p1 < /path/to/h3000s/mesa-pvr/0002-mesa-26.3.2-h3000s-imagination-pvr.patch
```

> Do **not** apply `0003-reference-window-fbcdc-delta-only.patch` on top of `0002`; it is already included in `0002`.

## License

- **Linux kernel / ACK sources**: Predominantly **GPL-2.0** (see upstream headers and `COPYING`).
- **Mesa 26.3.2 patches (`h3000s/mesa-pvr/`)**: Independent aggregation files. All 44 modified + 2 new files under `src/imagination/` and 5 of 6 outside files are **MIT** (see [`LICENSE-MESA-MIT.txt`](h3000s/mesa-pvr/LICENSE-MESA-MIT.txt)); the 1-line `blake3_impl.h` tweak applies to bundled BLAKE3 1.8.2 (CC0-1.0 / Apache-2.0).
- **Out-of-tree MT6630 Wi-Fi modules**: Not included in this tree; derived from MotorolaMobilityLLC connectivity module repositories (see [`h3000s/CREDITS_WiFi.md`](h3000s/CREDITS_WiFi.md)).

## Contributors & Credits

- **[XJLS-PBHC](https://github.com/XJLS-PBHC)** — Project owner, hardware testing, integration, and repository maintenance.
- **Antigravity (Google DeepMind)** — Kernel bring-up debugging, MT8173 `SUR_ALFA` & Dual-DSI/UFOE fixes, Wi-Fi DTS restoration, Linux 6.12.121 backporting, Mesa `pco` `shared_lod` optimization, patchset extraction, license compliance review, and documentation.
- **DeepSeek** — Collaborative debugging on display tearing/USB, MDP/VPU SPM MD32 SRAM power fix, and Android window-FBCDC (`H3_FBCDC_MOD`) investigation.
- **Upstream Projects**:
  - [`gpd-xdplus/linux-6.12`](https://github.com/gpd-xdplus/linux-6.12) (Linux 6.12 MT8173 base)
  - Android Common Kernel (`android16-6.12`)
  - [Mesa 3D](https://www.mesa3d.org/) & Imagination Technologies PowerVR `pvr` driver
  - [MotorolaMobilityLLC](https://github.com/MotorolaMobilityLLC) MT6630 connectivity kernel modules (see [`h3000s/CREDITS_WiFi.md`](h3000s/CREDITS_WiFi.md))
