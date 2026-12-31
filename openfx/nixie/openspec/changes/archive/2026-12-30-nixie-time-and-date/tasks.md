# Tasks

## 1. NE-2 Separator Asset Packing and Loading

- [x] 1.1 Update `tools/pack_assets.py` and `CMakeLists.txt` to pack `colon_off.exr`, `colon_delta.exr`, `decimal_off.exr`, and `decimal_delta.exr` alongside the 11 digit EXRs into `NixieTube.ofx.bundle/Contents/Resources/assets/`, cropping the 4 separator plates horizontally to their union alpha bounding box (`+8 px` margin) while preserving the exact vertical crop range of the digit tubes; run `cmake --build build --target nixie_packed_assets` and verify all 15 EXRs have zero NaNs/Infs/negatives, matching vertical heights, and preserved peak radiance.
- [x] 1.2 Extend `TubeAssetSet` and `src/AssetLoader.h/.cpp` to load the 4 separator plates (`sepWidth`, `sepHeight`, `sepLayersHalf[4]`), auto-cropping custom 15-file directories with digit-matched vertical bounds and falling back seamlessly to bundled separator plates when a custom directory contains only the 11 digit EXRs; extend `tests/test_assets.cpp` to cover full 15-file loading, digit-only custom fallback, and cache reuse, and verify `ctest -R test_assets` passes.

## 2. Heterogeneous Slot Layout and CPU/Metal Renderer Extension

- [x] 2.1 Generalize `src/Layout.h/.cpp` to lay out up to `kMaxSlots = 16` heterogeneous slots (`DigitTube`, `ColonBulb`, `DecimalBulb`, `BlankGap`) with `Tube Spacing` and `Separator Spacing` while keeping homogeneous digit-only layout identical to existing behavior; extend `tests/test_layout.cpp` to verify heterogeneous Clock (`HH:MM:SS.dd`) and Date (`YYYY.MM.DD`) centering, narrow separator aspect ratios, and spacing, and verify `ctest -R test_layout` passes.
- [x] 2.2 Extend `RenderParams`, `src/CpuRenderer.h/.cpp`, and `src/MetalKernel.mm` to render `DigitTube`, `ColonBulb`, `DecimalBulb`, and `BlankGap` slots using a second cached 4-slice `MTLTextureType2DArray` on Metal and matching bilinear synthesis on CPU (including illuminated, dimmed/unlit glass-only, and bloomed separators); extend `tests/test_cpu_renderer.cpp` and `tests/test_metal_parity.mm` to verify colon/decimal synthesis and Metal-vs-CPU parity with separators, and verify `ctest` passes.

## 3. Clock and Date Animation Engine

- [x] 3.1 Refactor the stateless `invCurve` per-slot cross-fade solver out of `src/DigitAnimator.cpp` into a reusable helper shared across Counter, Clock, and Date animators, verifying existing `test_animator` tests continue to pass unchanged.
- [x] 3.2 Implement `ClockAnimator` in `src/TimeDateAnimator.h/.cpp` supporting directly keyframeable `Hours`, `Minutes`, `Seconds`, `Milliseconds`, continuous total-seconds forward/backward rollover, optional keyframeable `Auto-Tick Rate` + `Tick Start Frame`, `Show Hours/Minutes/Seconds`, `Fractional Seconds Digits` (`0`–`3`), `Hours Mode` (`24-Hour`, `12-Hour`, `Stopwatch`), `Leading Zeros` (leftmost visible unit only), `Colon Mode` (`Steady On`, `Blink 1 Hz`, `Pulse 1 Hz`, `Off`), `Step at Keyframes`, `Display Power`, and stateless cross-fading.
- [x] 3.3 Implement `DateAnimator` in `src/TimeDateAnimator.h/.cpp` supporting directly keyframeable `Year`, `Month`, `Day` with Howard Hinnant Gregorian civil-day calendar interpolation (leap years including century rules, 28/29/30/31-day months, Dec ↔ Jan rollover forward/backward), `Show Year/Month/Day`, `Date Order` (`Y-M-D`, `M-D-Y`, `D-M-Y`), `Year Format` (`YYYY`, `YY`), `Separator Style` (`Decimal Dot (.)`, `Colon (:)`, `Space`), `Leading Zeros`, `Step at Keyframes`, `Display Power`, and stateless cross-fading.
- [x] 3.4 Add comprehensive unit tests in `tests/test_time_date.cpp` (registered in CTest) covering Clock forward/backward base-60 rollover, 24h/12h/Stopwatch wrapping, fractional seconds, live `Auto-Tick Rate`, colon blink/pulse/off, Date leap-year (`2024-02-28 -> 02-29 -> 03-01`) vs non-leap-year (`2025-02-28 -> 03-01`), century leap rules (`1900` vs `2000`), year rollover (`1999-12-31 -> 2000-01-01`), all date orders/subsets/separators, stepped keyframes, and random-access determinism; verify `ctest` passes.

## 4. OpenFX Clock & Date Plugin Registration and Documentation

- [x] 4.1 Register `Nixie Clock` (`com.nixie.NixieClockGenerator` / `com.nixie.NixieClock`) and `Nixie Date` (`com.nixie.NixieDateGenerator` / `com.nixie.NixieDate`) alongside `Nixie Tube` inside `src/NixieTubePlugin.h/.cpp` (all 6 entry points sharing `AssetCache`, Metal texture caches, color/look/layout/animation groups, and making all numeric parameters keyframeable), dynamically hiding irrelevant controls; verify `cmake --build build -j` builds with zero warnings, `OfxGetNumberOfPlugins() == 6`, `otool -L` has zero non-system dylibs, and all CTests pass.
- [x] 4.2 Update `README.md` with documentation for `Nixie Clock`, `Nixie Date`, their parameters, and the optional 4 separator EXR files in custom asset folders; verify documented build and test commands run cleanly.

## 5. DaVinci Resolve Verification

- [x] 5.1 Install the updated `NixieTube.ofx.bundle` via `./tools/install.sh` and verify in DaVinci Resolve that `Nixie Tube`, `Nixie Clock`, and `Nixie Date` all appear under **Edit -> Effects -> Generators** and **Open FX -> Filters -> Nixie**, render right-side-up with camera-aligned NE-2 colon/decimal bulbs, and preserve existing `Nixie Tube` clips cleanly.
- [x] 5.2 Verify `Nixie Clock` (keyframed rollover, `Auto-Tick Rate`, 24h/12h/Stopwatch, fractional seconds, colon blink/pulse) and `Nixie Date` (leap-year rollover, date orders, `YYYY`/`YY`, dot/colon/space separators, unit visibility toggles, `Step at Keyframes`, cross-fade alignment) in DaVinci Resolve on Metal.
