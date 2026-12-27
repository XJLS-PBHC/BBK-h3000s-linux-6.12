# Mesa 26.3.2 PowerVR (`pvr`) patches for H3000S (Android 16 GSI)

This directory stores the **patch series** for the patched Mesa **26.3.2**
PowerVR Vulkan driver (`libvulkan_powervr_mesa.so`, deployed as
`/vendor/lib64/hw/vulkan.powervr.so`) used on the BBK S3 Pro (**H3000S**,
MT8173 / PowerVR Rogue GX6250) Android 16 GSI bring-up.

Patches are stored here instead of the full Mesa source tree or binary `.so`
to keep this kernel repository small and cleanly separate licenses.

## License and compliance

- **Linux kernel** in this repository is licensed under **GPL-2.0** (and its
  respective upstream licenses).
- **Mesa patches** (`0001`, `0002`, `0003`) are distributed as independent
  aggregation files alongside the kernel tree:
  - All 44 modified files and 2 added files under `src/imagination/` carry the
    **MIT** license (copyright notices preserved; see
    [`LICENSE-MESA-MIT.txt`](LICENSE-MESA-MIT.txt)).
  - Five of the six modified files outside `src/imagination/`
    (`meson.build`, `src/compiler/nir/nir_intrinsics.py`,
    `src/util/disk_cache_os.c`, `src/util/u_gralloc/u_gralloc.c`,
    `src/util/u_gralloc/u_gralloc_fallback.c`) are **MIT**.
  - `src/util/blake3/blake3_impl.h` (1-line change setting
    `BLAKE3_USE_NEON 0`) is from bundled upstream BLAKE3 1.8.2 (dual-licensed
    under CC0-1.0 / Apache-2.0).
- All debug logging instrumentation (`PVR_DRAWLOG`, `fbcdc_chk`, submit timing)
  was removed prior to exporting these patches.
- This code is provided as-is, without warranty, and is not affiliated with
  Imagination Technologies, Mesa3D, MediaTek, or BBK.

## Files

| File | Description |
| --- | --- |
| `0001-mesa-26.3.2-h3000s-android-common.patch` | 6 files outside `src/imagination/`: SPIRV-Tools min version (`>= 2023.4`), `nir_intrinsics.py` variable `src_comp` for `smp*_pco`, `BLAKE3_USE_NEON 0`, Android per-UID shader cache dir, `u_gralloc` H3GR handle metadata parser (avoids `gralloc0`/`libhardware.so`). |
| `0002-mesa-26.3.2-h3000s-imagination-pvr.patch` | Complete `src/imagination/` diff vs. upstream `mesa-26.3.2` (44 modified + 2 added: `pvr_android.c`, `pvr_android.h`). Includes final5 baseline, empty-submit sync fix, FBCDC v2 (`DIRECT_8X8`), `pco` constant 2D `lod_bias` -> `shared_lod` optimization, 64MB/160MB BO caches, and window FBCDC (`H3_FBCDC_MOD = 0x50000001ULL`). |
| `0003-reference-window-fbcdc-delta-only.patch` | Standalone reference diff of the final window-FBCDC change (`vulkan/pvr_android.c`, `vulkan/pvr_image.c`). **Already included in `0002`** — do not apply on top of `0002`. |
| `h3000s-gralloc-window-fbcdc.patch` | Matching H3000S Android 16 gralloc/mapper patch (`allocator.cpp`, `h3000s_gralloc.h`, `mapper.cpp`) that allocates TWIDDLED+FBCDC buffers and exposes `INT_MODIFIER = 0x50000001`. |
| `LICENSE-MESA-MIT.txt` | Upstream Mesa MIT license text copied from `mesa-26.3.2/licenses/MIT`. |

## Summary of `src/imagination` changes (chronological)

1. **Android/PVR baseline (`b39bff1`)**: Android Vulkan WSI/AHB support
   (`pvr_android.c`/`pvr_android.h`), BO caches, slab VMA, CWE off, sync pool
   and `null_tmp` reuse.
2. **Sync fix (`bb1d594`)**: Fix empty-submit dropping `next_job_wait_sync`
   (fake signaled `acquireFence`).
3. **FBCDC v2 (`a582039`, `735e39b`)**: Enable `DIRECT_8X8` FBCDC v2 on safe
   2D `OPTIMAL` color RTs, including `INPUT_ATTACHMENT_BIT` (Skia offscreen
   RTs).
4. **Shader/TPU perf (`e59b4bc`)**: Promote constant 2D `lod_bias` to
   `shared_lod` (`pplod=false`) in `pco/pco_trans_nir.c`, fixing a major TPU
   slowdown caused by Skia's constant `lod_bias`.
5. **BO caches (`cb721dd`)**: Extend BO caches to 64 MB / 160 MB to reuse
   large RT/staging BOs.
6. **Window FBCDC (`0003`, folded into `0002`)**: Accept custom modifier
   `H3_FBCDC_MOD = 0x50000001ULL` in `pvr_android.c` and `pvr_image.c`,
   allowing TWIDDLED+FBCDC Android window buffers allocated by the patched
   H3000S gralloc/mapper (`h3000s-gralloc-window-fbcdc.patch`). See also
   [`../MESA_FBCDC_WINDOW_CHANGES.md`](../MESA_FBCDC_WINDOW_CHANGES.md).

## Applying the patches

Against an unmodified upstream **Mesa 26.3.2** tarball (`mesa-26.3.2.tar.xz`):

```sh
tar -xJf mesa-26.3.2.tar.xz
cd mesa-26.3.2
patch -p1 < /path/to/h3000s/mesa-pvr/0001-mesa-26.3.2-h3000s-android-common.patch
patch -p1 < /path/to/h3000s/mesa-pvr/0002-mesa-26.3.2-h3000s-imagination-pvr.patch
```

Both patches were verified with `patch -p1 --dry-run` against pristine
`mesa-26.3.2.tar.xz`.
