# WiFi（MT6630）驱动来源与署名 / Credits

H3000S 的 MT6630 WiFi 修复用到的 out-of-tree 模块（`wmt_drv.ko`、`wlan_drv_gen3.ko`、`wmt_chrdev_wifi.ko`、`vendor_syms.ko`）不在已推送的两个内核分支里（那两个是内核树源码）。它们的来源/修改如下，公开分发 WiFi 包或写 Release notes 时请带上这一段。

## 1. WMT / connectivity common
- 仓库：<https://github.com/MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-common>
- 本地：`/root/mt6630_build/common`，分支 `android-15-release-vvta35`
- 上游基线：`9104675 [ALPS09193875] wmt: check data size before sending`
- 我们在其上加了：`bc44e1b MT6630/H3000S: fix WMT detect power-off ordering, SDIO bounce buffers, and WiFi ON timeout`（后面还有适配 6.12 的编译/兼容性改动，见工作区）

## 2. WLAN core gen3
- 仓库：<https://github.com/MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-wlan-core-gen3>
- 本地：`/root/mt6630_build/gen3`，分支 `android-15-release-vvob35`
- 上游基线：`34ea351 [ALPS09332348] wlan_drv_gen3.ko:Adding a compile_commands.json Target`
- 我们加了：`e66b273 MT6630/H3000S: port gen3 to Linux 6.12, skip GET_FW_INFO, pad <16B SDIO writes to 16B`（以及后续在 gpd 6.12.121 下编译的 `CONFIG_IPV6`/`CFG80211_WEXT` 兼容修复）

## 3. WLAN adaptor（wmt_chrdev_wifi.ko）
- 对应的 Motorola 仓库：<https://github.com/MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-wlan-adaptor>
- 本地的 `/root/mt6630_build/adaptor` **没有 .git 记录**，无法确认确切的上游基线 commit；来源方向是上面的 wlan-adaptor，但需以实际文件比对为准。
- 本地还加了 `ADAPTOR_MODULE_NAME=wmt_chrdev_wifi`、编译 flags 等适配。

## 4. shim（vendor_syms.ko）
- `/root/mt6630_build/shim` **没有 .git 记录**，是本地为 Linux 6.12 mainline 补出的兼容 shim（导出缺失的 vendor 符号/头文件），不是 Motorola 原文件。

## 5. 其他参考
- <https://github.com/mnnoee/mt6789-connectivity>（本地 `/root/mt6630_port/mnnoee`，HEAD `08ef5f7`）——MT6789 移植参考/固件 patch，并非本机 MT6630 模块的直接来源，但参考过它的做法。
- 固件：`WMT.cfg`、`WIFI_RAM_CODE_MT6630`、`mt6630_patch_e3_0_hdr.bin`、`mt6630_patch_e3_1_hdr.bin`、`mt6630_ant_m1.cfg` 来自设备/旧 ACK WiFi initrd（`/tmp/ack_wifi_initrd/lib/firmware` 等）；闭源固件再分发前请确认许可。

## 合规提示
- Motorola 这些内核模块仓库是 Linux 内核树外模块，通常是 GPL-2.0；再分发 `wifi_gpd_bundle.tgz` / `*.ko` 时请附上对应源码或可获取的源码地址，并保留原仓库的 LICENSE / 文件头版权声明。
- 如果你在论坛帖/README 里写：“MT6630 WiFi 驱动来自 MotorolaMobilityLLC 的 connectivity-common / wlan-core-gen3 / wlan-adaptor，并有 H3000S 6.12 的适配修改”，就已经把署名写清了。链接建议都放上。
