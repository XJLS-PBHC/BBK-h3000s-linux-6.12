# Window FBCDC support — changes summary (2026-12-26)

## Goal
Let Android window / GPU render-target buffers use PowerVR FBCDC (PVRIC) to cut
GPU memory bandwidth for Skia's full-screen passes.

## Chain (allocator -> mapper -> Mesa)

### 1) h3000s gralloc (this repo, src/)
- `h3000s_gralloc.h`: added handle int slot `INT_MODIFIER = 14` (`kNumInts` 14 -> 15).
- `allocator.cpp`: in `allocate2()`, for `BufferUsage::GPU_RENDER_TARGET` buffers
  (layerCount==1, w,h>=128, bpp==4, <=2048) the allocation is now TWIDDLED:
  stridePx = next_pow2(w), allocSize = next_pow2(w)*next_pow2(h)*bpp
  (1536x2048 -> 2048x2048 -> 16 MiB), with a conservative FBCDC header-overlap
  check; sets `INT_MODIFIER = 0x50000001` (H3_FBCDC_MOD).
- `mapper.cpp`: `StandardMetadataType::PIXEL_FORMAT_MODIFIER` now returns the
  handle's INT_MODIFIER (was hardcoded 0 = DRM_FORMAT_MOD_LINEAR).
  -> Android `GraphicBufferMapper::getPixelFormatModifier` -> Mesa u_gralloc
  (`u_gralloc_imapper5_api.cpp` -> `getPixelFormatModifier`) -> `info.modifier`.

### 2) Mesa pvr (src/imagination/vulkan/ — in /tmp/mesa_build/mesa-26.3.2, not in git)
- defines `H3_FBCDC_MOD 0x50000001ULL` in pvr_image.c and pvr_android.c.
- `pvr_pick_modifier()`: accept H3_FBCDC_MOD in modifier list and explicit-modifier
  path (skip the LINEAR-only pitch assertions for it).
- `pvr_image_init_memlayout()`: for `VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT`
  with H3_FBCDC_MOD -> `PVR_MEMLAYOUT_TWIDDLED` (else LINEAR as before).
- `pvr_image_init_fbcdc()`: allow the MODIFIER_EXT/H3_FBCDC_MOD tiling (was
  OPTIMAL only); earlier also removed the `android_buffer_type != NONE` gate
  (aob=2 TWIDDLED images).
- `pvr_android.c: pvr_validate_gralloc_layout()`: accept H3_FBCDC_MOD.
- (debug instrumentation from this session was removed again:
  fbcdc_chk / submit timing / draw logs.)

## Verification
- After deploy + reboot: boot OK, Settings/Launcher render correctly (screenshot).
- `dumpsys SurfaceFlinger` buffer table changed:
  before `12288 KiB, 1536 (1536) x 2048` -> after `16384 KiB, 1536 (2048) x 2048`
  (FramebufferSurface) -> TWIDDLED+FBCDC layout in use.
- Frame time: Settings scroll p50 still ~44ms (598MHz) -> no gain observed;
  the pass is shader/ALU-bound, not bandwidth (same conclusion as SHADE).

## Build / deploy
- HAL: `python build_hals.py` in a16_hals -> out_bin/{mapper.h3000s.so,
  android.hardware.graphics.allocator-service.h3000s,...}
  -> adb root; mount -o remount,rw /vendor; push; chmod; reboot.
- Mesa: `cd /tmp/mesa_build/build_mesa_pvr && ninja -j16`
  -> src/imagination/vulkan/libvulkan_powervr_mesa.so
  -> push to /vendor/lib64/hw/vulkan.powervr.so; setprop ctl.restart zygote.
- Current deployed: vulkan sha 8d1ca6a6... (window-FBCDC build), mapper b1a88592...
