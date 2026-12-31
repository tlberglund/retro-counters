# Tasks

## 1. Project Scaffold, Build System, and Asset Packaging

- [x] 1.1 Create the CMake project structure (`CMakeLists.txt`, `src/`, `tests/`, `tools/`, `third_party/`), configure discovery of DaVinci Resolve's OpenFX 1.4 SDK (`RESOLVE_OFX_SDK_DIR` defaulting to `/Library/Application Support/Blackmagic Design/DaVinci Resolve/Developer/OpenFX`), and vendor `third_party/tinyexr.h` configured for macOS system `libz`; verify `cmake -B build` configures cleanly on `arm64`.
- [x] 1.2 Implement `tools/pack_assets.py` to compute the union alpha bounding box (`A > 1e-4` plus 8 px transparent margin) across `../assets/base_off.exr` and `delta_0.exr`..`delta_9.exr` and write lossless half-float ZIP EXRs into the build bundle's `Contents/Resources/assets/`; run the script and verify all 11 output EXRs share identical cropped dimensions, zero NaNs/Infs/negatives, and preserved peak radiance.
- [x] 1.3 Wire the CMake target to package `NixieTube.ofx.bundle` (`Contents/MacOS/NixieTube.ofx`, `Contents/Info.plist`, and `Contents/Resources/assets/*.exr`) and provide an install target/script for `/Library/OFX/Plugins`; verify a minimal stub builds into a valid bundle with zero non-system dependencies via `otool -L`.

## 2. EXR Asset Loader and Thread-Safe Cache

- [x] 2.1 Implement `src/AssetLoader.h/.cpp` using `tinyexr` + `libz` to load and validate an 11-file EXR asset set (`base_off.exr`, `delta_0.exr`..`delta_9.exr`) into RGBA16F buffers, resolve bundled assets via `dladdr()` relative to the `.ofx` binary, dynamically crop custom directories to their union alpha bounding box, and cache loaded sets thread-safely with fallback to bundled assets on invalid paths.
- [x] 2.2 Add unit tests in `tests/test_assets.cpp` verifying bundled asset loading, custom folder auto-cropping, fallback behavior when a custom path is missing or incomplete, and thread-safe cache reuse; verify `ctest` passes.

## 3. Digit Control and Stateless Cross-Fade Engine

- [x] 3.1 Implement `src/DigitAnimator.h/.cpp` supporting `Digit Count` (1–12), `Leading Zeros` toggle, `Display Power`, `Manual` mode (with `Step at Keyframes` and continuous interpolation), `Counter` mode (`Start Value`, signed `Rate`, `Start Frame`, optional `Stop Value` clamp), and `Per-Digit` mode (`Off`, `0–9`).
- [x] 3.2 Implement stateless cross-fade weight evaluation over `[t - D, t]` in `DigitAnimator` supporting `Frames` and `Seconds` units, `Fade Duration == 0` instant switching, `Linear` / `Smoothstep` / `Physical Nixie` curves, unchanged-digit lock, blank-to-digit/digit-to-blank fades, and smooth overlapping decay for transitions faster than `D`.
- [x] 3.3 Add comprehensive unit tests in `tests/test_animator.cpp` covering leading zeros (including value `0`), stepped vs interpolated Manual keyframes, Counter up/down with stop clamp and pre-start frames, Per-Digit mode, frame/second fade durations, random-access determinism, unchanged-digit stability, and fast overlapping transitions; verify `ctest` passes.

## 4. Color Space Pipeline and Compositing Math

- [x] 4.1 Implement `src/ColorTransform.h/.cpp` (shared header/math mirrored in Metal) for AgX-inspired display tone-mapping (`Rec.709 (Gamma 2.4)`, `sRGB`), exact 3x3 linear gamut conversions (`Linear Rec.709`, `DaVinci Wide Gamut`, `ACEScg`/`AP1`), transfer curves (`Rec.709`, `sRGB`, `DaVinci Intermediate`, `ACEScct`), and linear premultiplied-alpha Over compositing (`fg + bg * (1 - fg.a)`).
- [x] 4.2 Add unit tests in `tests/test_color.cpp` verifying Rec.709/sRGB OETF round-trip accuracy, scene-referred matrix precision against reference primaries, smooth monotonic highlight roll-off on `R=28` neon values without channel-clipping artifacts, untouched background pass-through where `A == 0`, and premultiplied glass blending; verify `ctest` passes.

## 5. Multi-Tube Renderer (CPU and Metal GPU)

- [x] 5.1 Implement `src/Layout.h/.cpp` to compute per-tube screen rectangles from `Digit Count`, `Scale`, `Position (X, Y)`, and `Tube Spacing` with top-down EXR to bottom-up OpenFX Y-coordinate mapping, and add layout unit tests verifying centering, spacing, and aspect preservation.
- [x] 5.2 Implement the multi-threaded CPU renderer in `src/CpuRenderer.h/.cpp` performing bilinear-filtered additive synthesis (`ambient * base + brightness * sum(w_d * delta_d)`), optional quarter-res separable linear Gaussian bloom (`Glow / Bloom`), color space conversion, and premultiplied Over compositing; add an automated offline render test verifying single-digit, cross-fade, blank, glow, and glass-over-background outputs.
- [x] 5.3 Implement the Metal GPU renderer in `src/MetalKernel.mm` uploading the 11 RGBA16F asset layers as an `MTLTextureType2DArray` cached per `(MTLDevice, assetKey)`, executing the additive synthesis, quarter-res separable linear bloom (bypassed when `Glow == 0`), and color/compositing compute kernels on Resolve's `MTLCommandQueue` and `MTLBuffer` pixel buffers.
- [x] 5.4 Add a Metal-vs-CPU parity test (`tests/test_metal_parity.mm`) executing both renderers on identical inputs (display-referred, scene-referred, with and without glow, Generator and Filter compositing) and verifying maximum per-pixel error stays within float tolerance.

## 6. OpenFX Host Integration and Inspector UX

- [x] 6.1 Implement `src/NixieTubePlugin.h/.cpp` registering `com.nixie.NixieTube` in both `OFX::eContextGenerator` and `OFX::eContextFilter`, declaring all parameter groups (`Display`, `Manual`, `Counter`, `Per-Digit`, `Animation`, `Layout`, `Look & Color`, `Assets`), dynamically showing/hiding mode- and context-specific parameters in `changedParam()`, and wiring `render()` to `DigitAnimator`, `AssetLoader`, and the Metal/CPU `OFX::ImageProcessor`.
- [x] 6.2 Implement Resolve keyframe query handling (`getNumKeys()` / `getKeyTime()`) with automatic fallback to trailing-window `getValueAtTime()` sampling when a host context does not expose keyframe metadata; verify the full plugin builds cleanly and passes `otool -L` zero-external-dylib checks.
- [x] 6.3 Document build, installation (`/Library/OFX/Plugins`), parameter usage, and custom asset folder format in `README.md`; verify the documented build and install commands run as written.

## 7. DaVinci Resolve Integration Verification

- [x] 7.1 Install `NixieTube.ofx.bundle` into `/Library/OFX/Plugins` and verify DaVinci Resolve loads it cleanly in both Generator (Edit timeline transparent overlay) and Filter (clip / Adjustment Clip / Fusion node) contexts, confirming right-side-up tube orientation and semi-transparent glass compositing over dark and bright footage.
- [x] 7.2 Verify Manual stepped keyframes (`getNumKeys`/`getKeyTime` vs fallback), Counter mode, Per-Digit mode, Leading Zeros, Frames vs Seconds cross-fades, random-access scrubbing, Output Color Space modes (`Rec.709`, `Linear Rec.709`, `DWG/Intermediate`, `ACEScct`), and Metal real-time playback in Resolve.
