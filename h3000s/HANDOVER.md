# 步步高 S3 Pro（H3000S）移植交接文档

> 编写日期：2026-12-27  
> 适用机型：BBK / EEBBK S3 Pro（代号 **H3000S**，MediaTek **MT8173**，PowerVR Rogue **GX6250**，1536×2048 双路 DSI BOE `nt35523` 屏）  
> 本项目为社区非官方移植，与步步高 / 联发科 / Imagination Technologies / Mesa3D / GPD 无关，按原样提供，不作任何担保。

---

## 1. 仓库与分支总览

### 1.1 Linux 6.12 主线 & Android 16 GSI & Mesa 补丁（主力仓库）
- **仓库**：<https://github.com/XJLS-PBHC/BBK-h3000s-linux-6.12>
- **分支对照**：

| 分支 | 基线 | 当前 HEAD | 用途与状态 |
| --- | --- | --- | --- |
| `H3000S-Linux6.12`（默认） | [`gpd-xdplus/linux-6.12`](https://github.com/gpd-xdplus/linux-6.12) (`07ca610fd`, Linux 6.12.121) | `27e899caa`（不含本文档提交） | Alpine Linux 6.12.121：双路 DSI 亮屏、`SUR_ALFA`、8250 earlycon、VPU/MDP SRAM、TEE `VMAP_STACK`、A53 capacity=440、MT6630 Wi-Fi DTS、PowerVR 固件加载，含最终 `.config`、打包脚本与 Mesa 26.3.2 补丁集 |
| `h3000s-ack16-6.12` | Android Common Kernel 6.12.97 (`f95350d9b`) | `a08978ac1` | Android 16 GSI（`6.12.97-4k-h3000s`）自包含 9-commit 快照，**与 `H3000S-Linux6.12` 无共同 git 祖先，勿相互 PR** |

- **`h3000s/` 关键文件索引**：
  - `h3000s/README.md` — 6.12 构建说明与关键配置提醒
  - `h3000s/configs/config-gpd-6.12.121-final` — 6.12.121 最终内核配置
  - `h3000s/scripts/` — 构建脚本与 Alpine `boot.img`/initrd 打包工具（`mk_alpine_boot_v2.py` 等）
  - `h3000s/mesa-pvr/` — **MIT 许可**的 Mesa 26.3.2 PowerVR (`pvr`) 完整补丁集（详见第 4 节）
  - `h3000s/MESA_FBCDC_WINDOW_CHANGES.md` — Android 窗口 FBCDC 实验记录与结论
  - `h3000s/CREDITS_WiFi.md` — 树外 MT6630 Wi-Fi 模块来源与 GPL-2.0 合规说明

### 1.2 Linux 3.18 内核 + `nt35523_fhd_vdo_boe` LCM 驱动
- **仓库**：<https://github.com/XJLS-PBHC/android_kernel_eebbk_mt8176>（Fork 自 [`EEBBK-QMUR-Devs/android_kernel_eebbk_mt8176`](https://github.com/EEBBK-QMUR-Devs/android_kernel_eebbk_mt8176)）
- **分支**：`EEBBK-8176-android-N`（上游基线 `4b4309c7`）
- **关键提交**：
  - `91c4018f` — `nt35523_fhd_vdo_boe` 驱动本体 + 其余 11 个最小编译/点亮修复（共 16 个文件，`+859 / -34`）
  - `12a7cafa` — 根目录 `README.md`（包含全部 16 个文件的详细对照表与 GCC 4.9 编译说明）
- **协议**：GPL-2.0

### 1.3 树外参考仓库与上游资料
- **MT6630 Wi-Fi（树外模块，未包含在内核树中）**：
  - [`MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-common`](https://github.com/MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-common)（分支 `android-15-release-vvta35`）
  - [`MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-wlan-core-gen3`](https://github.com/MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-wlan-core-gen3)（分支 `android-15-release-vvob35`）
  - [`MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-wlan-adaptor`](https://github.com/MotorolaMobilityLLC/vendor-mediatek-kernel_modules-connectivity-wlan-adaptor)
  - 移植参考：[`mnnoee/mt6789-connectivity`](https://github.com/mnnoee/mt6789-connectivity)
  - 说明：6.12 编译 `wlan_drv_gen3.ko` 必须开启 `CONFIG_CFG80211_WEXT=y`（依赖 `wireless_send_event`）。
- **上游主线 / Chromebook 参考**：
  - [`gpd-xdplus/linux-6.12`](https://github.com/gpd-xdplus/linux-6.12)（Linux 6.12 MT8173 基础）
  - ChromiumOS 内核（MT8173 `oak`/`elm`/`hana`）：<https://chromium.googlesource.com/chromiumos/third_party/kernel/>（详见第 5 节 `img-rogue` 调研结论）
  - Mesa 3D 26.3.2 上游源码：<https://www.mesa3d.org/>

---

## 2. 硬件与启动参数速查

| 项目 | 参数 / 备注 |
| --- | --- |
| SoC | MediaTek MT8173（big.LITTLE：2× A72 + 2× A53） |
| GPU | PowerVR Rogue **GX6250**，硬件 BVNC **`4.40.2.51`** |
| 主线 GPU 固件 | `rogue_4.40.2.51_v1.fw`（Linux 6.8+ `drivers/gpu/drm/imagination`） |
| 原厂 Android 7.0 GPU 栈 | `Rogue_DDK_Android rogueddk 1.7@4167538` + `rgx.fw.signed`（库：`libsrv_um.so` / `libIMGegl.so` / `libGLESv1_CM_mtk.so` / `libGLESv2_mtk.so` / `gralloc.mt8173.img.so`） |
| 屏幕 / LCM | BOE **`nt35523`**，**1536×2048**，双路 DSI（`LCM_INTERFACE_DSI_DUAL`），4-lane，`BURST_VDO_MODE`，RGB888，**`UFOE lr_mode_en = 1`** |
| LCM 变体与引脚 | `cmdline` 参数 `lcm_vendor_id=`（`0` = PLL 500 MHz，`1` = PLL 425 MHz）；`reg-lcm-1v8` 供电；GPIO：`rst=1016`, `enp=985`, `enn=987` |
| Wi-Fi / BT | MT6630（6.12 下依赖 `mmc3`、`regulator-combo-vmmc`、`connectivity-combo` DTS 节点） |
| 加速度计 | LIS3DH（`i2c2`，6.12 `ack_612` 分支已接 IIO） |
| `boot` 分区 | **16 MB**；Android `boot.img` 参数：`page_size=2048`, `kernel_addr=0x40080000`, `ramdisk_addr=0x44000000`, `tags_addr=0x4e000000`, `cmdline="bootopt=64S3,32N2,64N2"` |
| `system` 分区 | `/dev/block/platform/mtk-msdc.0/11230000.MSDC0/by-name/system`（`mmcblk0p22`，已扩容为 **5 GB / 5,368,709,632 bytes**） |

---

## 3. Linux 6.12 关键修复与踩坑记录

这些修复都已经分别提交在 `H3000S-Linux6.12` 与 `h3000s-ack16-6.12` 中，接手时直接复用即可，避免重复踩坑：

1. **双路 DSI / UFOE 亮屏与防撕裂**（`a7bf6ed9f`, `ff8d2664d`, `089e60664`）
   - 内核接管显示前必须 quiesce LK 残留的 OVL/RDMA，并正确复位 UFOE/DSI。
   - **6.12 配置红线**：DRM 必须编入内核（`CONFIG_DRM=y`, `CONFIG_DRM_MEDIATEK=y`, `CONFIG_MTK_MMSYS=y`, `CONFIG_MTK_CMDQ=y`, `CONFIG_PHY_MTK_MIPI_DSI=y`, `CONFIG_DRM_PANEL_BOE_NT35523=y`），编译成模块会导致黑屏；同时禁用 `CONFIG_DRM_MEDIATEK_DP` 和 `CONFIG_DRM_MEDIATEK_HDMI`。
2. **MT8173 `SUR_ALFA` 硬件预乘 Alpha 混合**（`ce601048d` / `089e60664`）
   - MT8173 OVL 硬件不支持 `OVL_CON_CLRFMT_MAN`；开启 `DISP_REG_OVL_PITCH[31:16] = 0x80a00000`（`mt8173_sur_alfa=2157969408`）后，解决了弹窗/浮层菜单阴影滞后与 Alpha 混合异常，已实机验证。
3. **TEE `VMAP_STACK` 修复**（`a08978ac1` / `743bede57`）
   - 修复 ARM64 开启 `VMAP_STACK` 时 TEE 调用槽位栈地址错误导致的异常。
4. **MDP / VPU SPM MD32 SRAM 上电修复**（`9d39b7f05` / `089e60664`）
   - VPU SRAM 上电已修复（调试打点已清理）；MDP 已知状态：第一帧正常，第二帧仍有 IPI timeout 待查。
5. **CPU 调度（EAS）调优**
   - A53 原先 `cpu_capacity` 偏高导致线程难以上大核；DTS 调整 `capacity-dmips-mhz = <440>`。
6. **MT6630 Wi-Fi DTS**（`7abd29273` / `089e60664`）
   - 补回 `mmc3`、`mmc3default`、`mmc3uhs`、`cfg_gpio{69,38,2}_*`、`regulator-combo-vmmc`、`connectivity-combo` 节点；6.12 下 `wlan0` 已实测 UP。
7. **8250 earlycon 防卡死**（`ee9bb29f9` / `089e60664`）
   - 修复 `8250` bootconsole 在启动阶段卡死的问题。

### 6.12 构建速查
```sh
cp h3000s/configs/config-gpd-6.12.121-final .config
make -j$(nproc) ARCH=arm64 LLVM=1 Image.gz modules mediatek/mt8173-eebbk-h3000s.dtb
cat arch/arm64/boot/Image.gz arch/arm64/boot/dts/mediatek/mt8173-eebbk-h3000s.dtb > Image.gz-dtb
```

---

## 4. Mesa 26.3.2 PowerVR (`pvr`) 补丁集（Android 16 GSI）

全部补丁位于 `BBK-h3000s-linux-6.12` 仓库的 [`h3000s/mesa-pvr/`](mesa-pvr/README.md)，已对官方 `mesa-26.3.2.tar.xz` 通过 `patch -p1 --dry-run` 校验，调试日志已全部清除。

- **应用方式**：
  ```sh
  tar -xJf mesa-26.3.2.tar.xz
  cd mesa-26.3.2
  patch -p1 < /path/to/h3000s/mesa-pvr/0001-mesa-26.3.2-h3000s-android-common.patch
  patch -p1 < /path/to/h3000s/mesa-pvr/0002-mesa-26.3.2-h3000s-imagination-pvr.patch
  ```
  > `0003-reference-window-fbcdc-delta-only.patch` 已合入 `0002`，**不要重复 apply**。
- **核心优化与结论**：
  1. `pco` 常量 2D `lod_bias` → `shared_lod`（`pplod=false`）：解决 Skia 常量 `lod_bias` 触发 GX6250 TPU 慢路径的问题（实测提升 3.2×–4.8×）。
  2. FBCDC v2（`DIRECT_8X8`）：启用安全的 2D `OPTIMAL` color RT 及 `INPUT_ATTACHMENT_BIT`（Skia 离屏 RT）。
  3. 空提交丢 `next_job_wait_sync` 同步修复；BO 缓存扩展至 64 MB / 160 MB；`u_gralloc` 解析 H3GR 自定义 handle。
  4. **窗口 FBCDC 实测结论**（`H3_FBCDC_MOD = 0x50000001`，配套 `h3000s-gralloc-window-fbcdc.patch`）：可正常点亮渲染，但设置页滑动 p50 仍在 ~44 ms（598 MHz），**说明全屏 Skia pass 的瓶颈在 shader/ALU，而非显存带宽**。
- **开源合规**：`src/imagination/` 下 44 个修改文件与 2 个新增文件，以及外部 6 个文件中的 5 个均为 **MIT**（见 `h3000s/mesa-pvr/LICENSE-MESA-MIT.txt`）；`blake3_impl.h`（1 行 `BLAKE3_USE_NEON 0`）属 BLAKE3 1.8.2（CC0-1.0 / Apache-2.0）。

---

## 5. ChromeOS `img-rogue` 调研与 `1.7` vs `1.10` 实测 ABI 对比

如果后续想尝试闭源 `img-rogue` (`pvrsrvkm`) 以追求比当前开源 Mesa 更高的 GX6250 GLES 性能，以下是直接从 `chromium.googlesource.com` 核实的数据（省去重复踩坑）：

### 5.1 各分支真实 DDK 版本对照

| 来源 / 分支 | `img-rogue` 版本 | `BSCONTROL` | 关键备注 |
| --- | --- | --- | --- |
| 当前设备（Android 7.0 / 3.18） | **`1.7@4167538`** | `Rogue_DDK_Android` | 固件 `rgx.fw.signed`（BVNC `4.40.2.51`） |
| `chromeos-3.18` | **`1.10@5221057`** | `Rogue_DDK_ChromiumOS` | `drivers/gpu/drm/img-rogue/1.10/` |
| `chromeos-5.4` | **`1.10@5221057`** | `Rogue_DDK_ChromiumOS` | **自带 `configs/rgxconfig_km_4.V.2.51.h`，BVNC 与本机完全匹配**；含 `mt8173-elm`/`hana` |
| `chromeos-4.19` | **`1.17@6210866`** | `Rogue_DDK_ChromiumOS` | `drivers/gpu/drm/img-rogue/1.17/` |
| `chromeos-5.10` | **无（404）** | — | `drivers/gpu/drm/` 下仅保留 `mediatek`，无 `img-rogue` |

### 5.2 `1.7@4167538` vs `1.10@5221057` 头文件逐项对比结果
- **DRM ioctl 外壳**：**完全一致**（`DRM_IOCTL_PVR_SRVKM_CMD` = cmd 0，`PVRSRV_BRIDGE_PACKAGE_TAG` 布局一致）。
- **Bridge 组号**：`0..12`, `14..22`, `128 (RGXTQ)`, `129 (RGXCMP)` 相同；因删掉 `130 (RGXINIT)`，`RGXTA3D..RGXTQ2` **全部统一 `-1`**；`13` 从 `CACHERANGEBASED` 变为 `CACHE`，新增 `23 (SYNCTRACKING)`, `24 (SYNCFALLBACK)`。
- **8 个核心 + RGX Bridge 结构体**：共 **173 个完全一致，仅 19 个有变动**（`srvcore` 1、`mm` 4、`sync` **0**、`dmabuf` 1、`rgxta3d` 5、`rgxtq` 3、`rgxcmp` 3、`rgxkicksync` 2）。
  - 单看 Bridge 层，转换垫片的工作量其实可控（主要差异是 `KICKTA3D` 拆成 TA/3D 双 fence、`OUT_CONNECT` 字段调整、删 `sMCUFenceAddr`/`sVFPPageTableAddr`、命令号小幅偏移）。
- **真正卡点在固件共享内存层（`RGXFWIF_*`）**：
  - `RGXFWIF_CCB_CMD_HEADER`（每条提交给 GPU 的命令头）：`1.7` 为 `sWorkloadDataFWAddr` + `sWorkEstKickData`；`1.10` 改为 `sWorkEstKickData` + `sRobustnessResetReason` + `ui32SubmissionOrdinal`（字段顺序/大小全变）。
  - `RGXFWIF_HWRTDATA` 新增 `bLastWasPartial`，移除 `sVFPPageTableAddr`。
  - `rgx_fwif_km.h` 有 6 个关键结构变化（`FREELIST_GS_DATA`、`MMUCACHEDATA`、`KCCB_CMD_KICK_DATA`、`FWCCB_CMD`、`CONTEXT_RESET_DATA`、`POWER_REQUEST`），`RGXFW_ALIGN_CHECKS_INIT_KM` 启动校验也不同，故 **`1.7` 固件无法搭配 `1.10` 内核**。
  - 若搭配 **`1.10` 固件 + `1.10` 内核 + `1.7` 用户态垫片**：`rgx_fwif_alignchecks.h` 中 `RGXFW_ALIGN_CHECKS_INIT0` 的检查项意外一致，但闭源内部 `RGXFWIF_CMDTA`/`CMD3D`/`CMDTRANSFER` 位域语义仍需实机验证。

---

## 6. 推荐后续接手路线

### 路线 A（最稳、长期价值最高）：继续完善 **Linux 6.12 + 开源 Mesa `pvr`**
- 重点待办：
  1. 解决 **MDP 第二帧 IPI timeout**（VPU SRAM 已通）。
  2. 为 Android 16 GSI 实现 **LIS3DH `sensors` AIDL HAL**（内核 IIO 节点已就绪）。
  3. 排查 Skia 全屏 1536×2048 pass 的 **shader/ALU 瓶颈**（Mesa `pco` 编译器优化，以及上游对 GX6250 `pixel merging` 安全性的进展）。
  4. Alpine Linux 6.12.121 下验证 Wayland/X11 桌面 + PowerVR Vulkan 渲染。

### 路线 B（冲闭源 GX6250 极限性能）：**`chromeos-5.4` + `img-rogue 1.10@5221057`**
1. **不要一开始就写 `1.7 → 1.10` 垫片**；先 shallow clone `chromeos-5.4`，从 6.12 仓库移植最小显示/启动补丁（双路 DSI、`nt35523`、`UFOE`、8250、TEE `VMAP_STACK`），打开 `CONFIG_DRM_POWERVR_ROGUE_1_10`（`rgxconfig_km_4.V.2.51.h`）。
2. 先从 ChromeOS `elm`/`hana` 官方 recovery 镜像提取**同版本原生 `1.10@5221057` 用户态（glibc/GBM）+ 固件**，在 Linux 下跑通 `kmscube` / `glmark2` 建立已知正常基准。
3. 有了正常基准后，再考虑是否尝试写 `1.7@4167538` → `1.10@5221057` 垫片（届时定位问题会快得多）。

### 路线 C（维护老系统 **Android 7.0 / Linux 3.18**）
当前 `3.18`（`91c4018f`）已可启动 MIUI 10 且短时灭屏/亮屏正常，已知待修清单：
- `nt35523_fhd_vdo_boe.c` 中 `lcm_vgp_supply_disable()` 缺少 `regulator_is_enabled()` 保护，且需补测**拔 USB 长时 SPM 深睡唤醒**。
- `mtk-sdio: probe of 11260000.sdio failed with error -2` 及 `Driver 'mtk-sdio' is already registered`。
- `mtk-msdc: probe of 11240000.mmc failed with error -22`。
- `bq24196 7-006b: Fail to set 1.8V to reg-i2c: -22`，且电量计匹配为 `ariel_battery`。
- `[MU3D] fail to get vusb33`、`[AUXADC] auxadc_apmix_base error`、`mtk-uart: probe of 11003000.uart1 failed with error -22`。
- 启动警告：`cpuinfo_store_cpu`（CPU4）、`zone_movable_cma`、`update_securetime_thread_gb CreateSession error -65528`。

---

## 7. 致谢

- **[XJLS-PBHC](https://github.com/XJLS-PBHC)** — 项目发起、实机调试验证与仓库维护
- **Antigravity (Google DeepMind)** — 内核 bring-up、显示/Wi-Fi/Mesa 调试与优化、补丁整理及本文档
- **DeepSeek** — 撕裂/USB、MDP/VPU SRAM 上电修复及窗口 FBCDC 排查协作
- 上游项目：`gpd-xdplus/linux-6.12`、Android Common Kernel、`EEBBK-QMUR-Devs/android_kernel_eebbk_mt8176`、Mesa 3D & Imagination PowerVR、MotorolaMobilityLLC MT6630 内核模块
