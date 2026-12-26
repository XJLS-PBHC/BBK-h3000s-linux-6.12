# H3000S kernel build / Alpine boot packing scripts

These are the scripts used for the H3000S (gpd 6.12.121) builds, with the
original author's absolute paths replaced by repository-relative paths and
environment variables. Linux 6.12.121, release `6.12.121-g743bede5789b`.

## Files

| file | purpose |
|---|---|
| `build_gpd_612.sh` | `make ARCH=arm64 LLVM=1 Image.gz modules mt8173-eebbk-h3000s.dtb`, `modules_install` to `H3000S_MODS_ROOT`, cat Image.gz + dtb → `H3000S_IMAGE_GZ_DTB` |
| `gpd_drm_builtin.sh` | switch `.config` to built-in MediaTek DRM / panel (DRM was a module before; panel stayed dark) |
| `gpd_enable_wext.sh` | enable `CONFIG_CFG80211_WEXT` (selects WEXT_CORE) so out-of-tree MT6630 `wlan_drv_gen3.ko` can resolve `wireless_send_event` |
| `mk_alpine_boot_v2.py` | build Alpine 3.21 initrd (Alpine minirootfs + selected modules + `/init`) and repack the 16MiB MTK boot image |
| `bootimg.py`, `cpio.py` | small Python helpers imported by `mk_alpine_boot_v2.py` |
| `h3000s_boot_sta.sh` (optional) | runtime `/data/local/tmp/h3000s_boot.sh` example: load MT6630 WiFi, connect DCW, start dropbear & KDE |

Final gpd `.config` is in [`../configs/config-gpd-6.12.121-final`](../configs/config-gpd-6.12.121-final)
(it is not tracked by upstream Linux; copy it to the repository root as `.config`).

## Reproduce (from the repository root)

```sh
# 0) LLVM/clang/lld toolchain; e.g. Alpine: apk add clang lld llvm make python3 cpio gzip tar
cp h3000s/configs/config-gpd-6.12.121-final .config
make ARCH=arm64 LLVM=1 olddefconfig

# 1) kernel + modules + DTB (outputs under /tmp)
sh h3000s/scripts/build_gpd_612.sh
# -> /tmp/gpd_612_Image.gz-dtb, /tmp/h3000s_mods_v2

# 2) pack Alpine initrd and boot image
H3000S_BASE_BOOT=/path/to/m9_boot_fixed.img \
H3000S_ROOTFS_TAR=/path/to/alpine-minirootfs-3.21.10-aarch64.tar.gz \
H3000S_PVR_FW=/path/to/rogue_4.40.2.51_v1.fw \
python3 h3000s/scripts/mk_alpine_boot_v2.py
# -> $H3000S_OUT_BOOT (default /tmp/h3000s/m9_alpine612_v2_boot.img)
```

If you start from another base config instead of the provided final one, run
`sh h3000s/scripts/gpd_drm_builtin.sh` and `sh h3000s/scripts/gpd_enable_wext.sh`
before building. `H3000S_IMAGE_GZ_DTB` and `H3000S_MODS_ROOT` can override the
build outputs; `BASH` not required (plain POSIX sh).

## Inputs required by mk_alpine_boot_v2.py (not in this git repo)

- `H3000S_BASE_BOOT`: a 16MiB H3000S boot image to take the header from
  (default: `h3000s/images/m9_boot_fixed.img`). The header's ramdisk address
  is patched to 0x48000000 and the cmdline to
  `bootopt=64S3,32N2,64N2 cpuidle.off=1 clk_ignore_unused pd_ignore_unused`.
- `H3000S_ROOTFS_TAR`: Alpine aarch64 minirootfs (3.21.10 used originally).
- `H3000S_PVR_FW`: optional PowerVR firmware blob `rogue_4.40.2.51_v1.fw`
  (proprietary; don't redistribute without checking its license).
- `H3000S_MODS_ROOT`: modules_install output of step 1.
- `H3000S_OUT_BOOT`, `H3000S_WORKDIR`, `H3000S_INITRD_WORK`, `H3000S_CPIO_GZ`:
  optional output/work path overrides.

The script builds the initrd with:
- selected in-tree modules from `modules.dep` (PowerVR, DRM/DSI, panel, goodix,
  cpufreq, thermal, keys, PWM, USB RNDIS, ...) and all their recursive deps;
- a `/init` that mounts pseudo filesystems, feeds `/dev/watchdog0` (Mediatek
  watchdog, 31 s), sets up a CDC-ACM USB serial gadget (`ttyGS0` 115200), loads
  the display modules and runs the ttyGS0 shell loop;
- the device serial number in the USB gadget strings was replaced with the
  generic `H3000S0001` (change it locally if you care).

Not included here: out-of-tree MT6630 WiFi sources (see `../CREDITS_WiFi.md`),
Mesa PowerVR source/binary, Alpine rootfs tar, PowerVR firmware blob, the
16MiB boot template, prebuilt images.

## Notes / known limits

- The 16MiB boot partition limit is enforced in `mk_alpine_boot_v2.py`
  (`assert len(out) <= len(blob)`).
- A DRM built-in config (`gpd_drm_builtin.sh`) was required for the panel to
  light; DRM as module gave a dark screen.
- `CONFIG_CFG80211_WEXT=y` was required for the MT6630 module build
  (`wireless_send_event` exported from wext-core.o).
- KDE rootfs (`kde.sqfs`, `kde_delta.sqfs`, `overlay.ko`, scripts) and the
  WiFi runtime bundle are separate from this kernel repo; see the README.
