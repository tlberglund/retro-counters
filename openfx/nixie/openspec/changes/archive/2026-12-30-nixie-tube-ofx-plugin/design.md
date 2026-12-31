# Design

## Context

See [proposal.md](proposal.md) for motivation and capability boundaries.

The plugin targets DaVinci Resolve on macOS (`arm64`) using the locally installed DaVinci Resolve OpenFX 1.4 SDK (`/Library/Application Support/Blackmagic Design/DaVinci Resolve/Developer/OpenFX/`), which provides `OFX::ImageEffect`, `OFX::ImageProcessor` with Metal (`processImagesMetal`) and multi-threaded CPU (`multiThreadProcessImages`) entry points, and C++ Support wrappers.

The source assets in `../assets/` are 11 lossless ZIP-compressed, 16-bit half-float RGBA scanline EXR files (`base_off.exr` and `delta_0.exr`..`delta_9.exr`) rendered in Blender Cycles (`1440 x 2160`, `lin_rec709_scene`, top-down `INCREASING_Y`, zero NaNs/Infs/negatives). Analysis of the assets established three critical invariants:
- The tube alpha silhouette occupies `x=[401..1038], y=[128..2116]` (~`638 x 1989` px), leaving ~60% empty horizontal canvas margin.
- All `delta_*` emission lies strictly inside the tube alpha silhouette (`max R where A < 0.01 == 0.0`), peaking near `R = 27.9–35.5, G = 7.1–8.2, B = 0.31–0.34` in linear Rec.709.
- ~`9.6%` of pixels are semi-transparent glass (`0.2 < A <= 0.8`) with premultiplied specular highlights (`RGB > A`), requiring premultiplied-alpha Over compositing (`fg.rgb + bg.rgb * (1 - fg.a)`).

## Goals / Non-Goals

**Goals:**
- Real-time 4K playback in DaVinci Resolve on Apple Silicon via Metal compute kernels, with bit-compatible multi-threaded CPU fallback.
- Completely self-contained `NixieTube.ofx.bundle` with zero non-system runtime dylib dependencies (`otool -L` restricted to `/System/Library/` and `/usr/lib/`).
- Stateless, thread-safe, random-access-safe animation and cross-fade evaluation suitable for out-of-order and multi-threaded Resolve renders.
- Clean separation of pure C++ logic (digit/cross-fade engine, color transforms, asset loader) from OpenFX/Metal glue so core math is unit-testable without launching Resolve.

**Non-Goals:**
- Windows/Linux builds or CUDA/OpenCL kernels in v1 (though keeping core math platform-neutral makes adding them straightforward later).
- Non-digit nixie tubes (colons, decimal points, minus signs) unless supplied via a future asset pack extension.
- On-screen OpenFX interactive overlay handles (`OfxInteract`) in v1; positioning and scaling use standard Inspector controls.

## Decisions

### 1. Asset Pre-Cropping and Bundling Strategy
- **Decision**: Add a build-time Python tool (`tools/pack_assets.py`) that reads `../assets/base_off.exr` and `delta_0.exr`..`delta_9.exr`, computes the union alpha bounding box across all 11 files (`A > 1e-4`) plus an 8-pixel transparent safety border (yielding ~`654 x 2005` px), and writes lossless half-float ZIP EXRs into `NixieTube.ofx.bundle/Contents/Resources/assets/`. At runtime, locate the bundle directory via `dladdr()` on a plugin symbol (resolving `../Resources/assets` relative to `Contents/MacOS/NixieTube.ofx`). If the user supplies a non-empty `Custom Asset Folder`, load and auto-crop that directory dynamically, falling back to bundled assets on error.
- **Rationale**: Cuts disk bundle size from ~45 MB to ~20 MB, reduces GPU VRAM from ~136 MB to ~56 MB (`654 * 2005 * 8 bytes * 11 slices`), and makes `Tube Spacing` operate on actual glass envelope width instead of 400 px of blank padding.
- **Alternatives considered**:
  - Loading uncropped EXRs from a fixed external path: fragile deployment, breaks single-bundle installation.
  - Pre-converting to a proprietary raw binary blob: saves EXR decode on startup (~150 ms) but prevents users from inspecting/swapping standard EXRs in custom folders. Half-float EXR decoding with `tinyexr` takes only a fraction of a second once per Resolve session.

### 2. Zero-Dependency EXR Decoding and Shared Asset Cache
- **Decision**: Vendor single-header `tinyexr` (`third_party/tinyexr.h`) configured to use macOS system `libz` (`#define TINYEXR_USE_MINIZ 0`, linked with `-lz`). Store decoded assets as 11 contiguous RGBA16F (`uint16_t[4]`) buffers in a process-wide thread-safe cache keyed by canonical directory path (`std::shared_ptr<TubeAssetSet>`), and cache uploaded Metal `MTLTextureType2DArray` (`MTLPixelFormatRGBA16Float`, 11 slices: slice 0 = `base_off`, slices 1..10 = `delta_0..9`) per `(id<MTLDevice>, assetKey)`.
- **Rationale**: Linking Homebrew `OpenEXR`/`Imath` dylibs causes `dlopen` failures when `/Library/OFX/Plugins` loads in Resolve on machines without matching `/opt/homebrew` paths. System `libz` is universally present on macOS. Using `texture2d_array<half>` enables hardware bilinear filtering across all 11 layers with a single texture binding.
- **Coordinate convention**: EXR scanlines are top-down (`y = 0` at top), whereas OpenFX buffers are bottom-up (`y = 0` at bottom). Flip `v = 1.0 - v` when mapping frame coordinates into tube texture UVs so tubes render right-side-up in both Metal and CPU paths.

### 3. Stateless Cross-Fade Weight Engine (`DigitAnimator`)
- **Decision**: Encapsulate all digit resolution and cross-fade weight calculation in a pure C++ module (`src/DigitAnimator.h/.cpp`) returning `std::array<float, 10> weights[12]` (one 10-element weight vector per active tube, `0.0..1.0`) for any render frame `t` and host frame rate `fps`.
- **Target digit evaluation `targetDigit(tube, time)`**:
  - Returns `-1` for `Off` (blank) or `0..9`.
  - **Manual mode**: If `Display Power` is off, returns `-1` for all tubes. Otherwise resolves the integer value at `time`: when `Step at Keyframes` is enabled and `Value` has `>= 1` keyframes (`getNumKeys() > 0`), binary-search `getKeyTime(k)` for the latest keyframe `t_k <= time` and read `getValueAtTime(t_k)` (holding the first keyframe value before keyframe 0); otherwise evaluate `std::floor(getValueAtTime(time) + 0.5)`.
  - **Counter mode**: If `time < StartFrame`, value = `StartValue`. Otherwise `v = StartValue + Rate * ((time - StartFrame) / fps)`, clamped to `StopValue` when `Use Stop Value` is enabled (clamping upward for `Rate > 0`, downward for `Rate < 0`), converted via `floor` (counting up) or `ceil` (counting down) so transitions occur cleanly on exact tick boundaries.
  - **Per-Digit mode**: Reads each tube's own keyframeable choice parameter (`Off`, `0..9`), respecting `Step at Keyframes` for each tube param.
  - **Leading zeros**: For numeric modes (`Manual`, `Counter`), extract `N` digits from `abs(value)` modulo `10^N`. When `Leading Zeros` is disabled, replace leading zero positions to the left of the most significant non-zero digit with `-1` (`Off`), while keeping the rightmost tube as `0` when `value == 0`.
- **Weight evaluation over `[t - D, t]`**:
  - Convert `Fade Duration` to frames `D` (`D = fadeDuration` if `Frames`, else `fadeDuration * fps`). If `D <= 0`, assign `1.0` to `targetDigit(tube, t)` (if `>= 0`).
  - Walk the transition events inside `[t - D, t]`:
    - Collect exact event timestamps (keyframe times in Manual/Per-Digit stepped mode, closed-form integer crossing times in Counter mode, or 1-frame sample grid in interpolated mode) sorted ascending, starting from the baseline state at `t - D`.
    - Each event transitions from `prevDigit` to `nextDigit` at time `t_e`, giving normalized elapsed progress `u = clamp((t - t_e) / D, 0, 1)`.
    - Compute per-digit envelope:
      - `Linear`: `in(u) = u`, `out(u) = 1 - u`.
      - `Smoothstep`: `s(u) = u*u*(3 - 2*u)`, `in(u) = s(u)`, `out(u) = 1 - s(u)`.
      - `Physical Nixie`: rapid gas ignition `in(u) = smoothstep(clamp(u / 0.35, 0, 1))`, smoother persistence decay `out(u) = pow(1 - u, 1.8)`.
    - For overlapping fast transitions (multiple events within `D`), apply each transition multiplicatively/additively per digit (`w[d]` tracks the decay of every recently extinguished digit and the ignition of the currently active digit, clamped to `[0, 1]`), guaranteeing that an unchanged digit stays locked at `1.0` and rapid ticking produces smooth multi-filament trailing persistence without snapping.
- **Alternatives considered**:
  - Stateful frame-to-frame cache of previous weights: breaks immediately under DaVinci Resolve's out-of-order background caching, parallel render threads, and timeline scrubbing.

### 4. Rendering, Linear Bloom, and Color Space Pipeline
- **Decision**: Structure rendering into two logical stages (collapsed into one pass when `Glow == 0`):
  1. **Tube Synthesis (Linear Rec.709 HDR)**:
     - Compute each tube's screen-space rectangle from `Digit Count`, `Scale` (normalized to output height), `Position (X, Y)`, and `Tube Spacing` (fraction of cropped tube width).
     - For each output pixel covered by tube `i`, sample `base_off` and only those `delta_d` slices with `w[i][d] > 1e-4`:
       ```
       rgb = ambient * base.rgb + brightness * sum(w[i][d] * delta_d.rgb)
       a   = base.a
       ```
     - When `Glow > 0`, write the synthesized linear tube RGBA to a transient half-float RGBA buffer, run a downsampled (quarter-res) separable 2-pass Gaussian blur on bright radiance (`max(0, rgb - threshold)`), and add `glowIntensity * blurred.rgb` back to the linear tube RGB (allowing halo light to spill cleanly outside `a == 0` pixels).
  2. **Color Transform & Premultiplied Over Compositing**:
     - **Display-referred modes (`Rec.709 (Gamma 2.4)`, `sRGB`)**:
       - Apply an AgX-inspired inset + filmic curve (rotate primaries slightly inward before sigmoid compression, then outset) to map unbounded linear Rec.709 tube radiance (`R ~ 28`) smoothly into `[0, 1]` linear while desaturating only the hottest filament core toward warm incandescent white-gold.
       - In `Filter` context with `Composite Over Input` enabled: if pixel has zero tube alpha and zero glow, copy input `bg` bit-identically; otherwise decode `bg` to linear via inverse OETF, compute premultiplied Over `out_lin = tube_tm + bg_lin * (1 - tube_a)`, and re-encode via OETF (`Rec.709` or `sRGB`).
       - In `Generator` context (or `Composite Over Input` disabled): encode `tube_tm` via OETF and output `out.a = clamp(tube_a + glow_alpha_hint, 0, 1)` (preserving exact `base.a` where glow is 0).
     - **Scene-referred modes (`Linear Rec.709`, `DaVinci Wide Gamut / Intermediate`, `ACEScg`, `ACEScct`)**:
       - Multiply linear Rec.709 tube radiance by the exact 3x3 chromaticity matrix (`Rec.709 -> DWG`, `Rec.709 -> AP1`, or identity). Do NOT tone-map.
       - In `Filter` context with `Composite Over Input` enabled: decode `bg` from target transfer curve (`Linear`, `DaVinci Intermediate` OETF^-1, or `ACEScct` OETF^-1), compute `out_lin = tube_ws + bg_lin * (1 - tube_a)`, and encode back to target transfer curve.
- **Metal Host Buffer Convention**: Per Resolve's `GainPlugin/MetalKernel.mm`, `_srcImg->getPixelData()` and `_dstImg->getPixelData()` on the Metal path are `id<MTLBuffer>` objects containing tightly packed `float4` RGBA pixels (width * height * 4 floats), and `_pMetalCmdQ` is `id<MTLCommandQueue>`. Allocate transient glow textures via a lightweight pool keyed by `(device, width, height)` to avoid per-frame allocations.

### 5. OpenFX Dual-Context and Parameter UX Design
- **Decision**: Register two plugin entry points from the single `NixieTube.ofx.bundle` (sharing the same implementation class, asset cache, and Metal textures): `com.nixie.NixieTubeGenerator` (exclusively `OFX::eContextGenerator`, so DaVinci Resolve exposes it in **Edit -> Effects -> Generators**) and `com.nixie.NixieTube` (exclusively `OFX::eContextFilter`, so Resolve exposes it in **Open FX Filters**, **Color**, and **Fusion**). Both display as `"Nixie Tube"` under grouping `"Nixie"`, with `kSupportsTiles = false` and `kSupportsMetalRender = true`.
- **Rationale**: Verified against Resolve's `OFXPluginCacheV2.xml`: when a single OFX plugin ID declares both `OfxImageEffectContextGenerator` and `OfxImageEffectContextFilter`, Resolve classifies it as a Filter and omits it from the Edit page's Generators bin. Splitting into two IDs inside one bundle matches how working Resolve generator bundles register.
- **Parameter groups** (cleanly organized in Resolve's Inspector using `OFX::GroupParamDescriptor`):
  - **Display**: `Mode` (`Manual` / `Counter` / `Per-Digit`), `Digit Count` (1–12, default 4), `Leading Zeros` (bool, default true), `Display Power` (bool, default true).
  - **Manual** (visible in Manual): `Value` (int, default 0), `Step at Keyframes` (bool, default true).
  - **Counter** (visible in Counter): `Start Value` (int, default 0), `Rate (per sec)` (double, default 1.0), `Start Frame` (int, default 0), `Use Stop Value` (bool, default false), `Stop Value` (int, default 0).
  - **Per-Digit** (visible in Per-Digit, showing only `Digit 1`..`Digit N`): 12 choice params (`Off`, `0`..`9`) + `Step at Keyframes` (bool, default true).
  - **Animation**: `Fade Units` (`Frames` / `Seconds`), `Fade Duration` (double, default 6.0 frames), `Fade Curve` (`Linear` / `Smoothstep` / `Physical Nixie`, default `Physical Nixie`).
  - **Layout**: `Scale` (double, default 0.5), `Position` (2D double, default `(0.5, 0.5)`), `Tube Spacing` (double, default 0.05).
  - **Look & Color**: `Output Color Space` (choice, default `Rec.709 (Gamma 2.4)`), `Filament Brightness` (double, default 1.0), `Tube Ambient` (double, default 1.0), `Glow / Bloom` (double, default 0.25), `Composite Over Input` (bool, Filter context only, default true).
  - **Assets**: `Custom Asset Folder` (string, `eStringTypeDirectoryPath`, default empty).
- Use `changedParam()` to toggle `setIsSecretAndDisabled()` dynamically so only the active mode's parameters clutter the Inspector.

## Risks / Trade-offs

- **Resolve `getNumKeys()` / `getKeyTime()` behavior across pages** -> Resolve's Edit, Color, and Fusion pages occasionally differ in how they expose keyframe metadata to OpenFX plugins. **Mitigation**: Validate keyframe inspection early in Resolve across Edit and Fusion; if `getNumKeys()` returns 0 while `getValueAtTime()` varies across `[t - D, t]`, automatically fall back to sampling `getValueAtTime()` across the trailing window so cross-fades never fail silently.
- **Generator premultiplied alpha expectations on Resolve's Edit page** -> Resolve composites Generators expecting premultiplied RGBA; linear glow extending outside `A == 0` with `A = 0` works additively in premultiplied Over (`fg + bg * (1 - 0)`), but Resolve's Edit track compositor can clamp RGB to A if alpha is 0 in some blend modes. **Mitigation**: Test transparent glow on the Edit page over both dark and bright footage; verify whether glow alpha needs `max(tube_a, max_channel(glow_tm))` or pure premultiplied additive output.
- **Resolve OpenFX SDK path coupling** -> The SDK lives at `/Library/Application Support/Blackmagic Design/DaVinci Resolve/Developer/OpenFX/`. **Mitigation**: Make `RESOLVE_OFX_SDK_DIR` a CMake cache variable defaulting to that standard macOS path with a clear configuration error if missing.
- **Glow performance at 4K** -> Full-res wide blur at 4K would add frame latency. **Mitigation**: Run the separable Gaussian bloom at 1/4 resolution (`960 x 540` for 4K) on Metal and bypass the glow pass completely when `Glow == 0`.
