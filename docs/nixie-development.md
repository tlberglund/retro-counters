# Nixie OpenFX Development & Build Guide

This document covers building, testing, packaging, and developing the native OpenFX 1.4 plugin suite in [`openfx/nixie/`](../openfx/nixie/).

---

## Requirements

- **macOS on Apple Silicon (`arm64`)** with Xcode Command Line Tools (`clang++`, `Metal.framework`, `Foundation.framework`)
- **CMake 3.20+**
- **Python 3** (used by `tools/pack_assets.py` during build to pre-crop lossless 16-bit half-float EXRs)
- **DaVinci Resolve OpenFX Developer SDK** — Installed automatically by DaVinci Resolve at:
  `/Library/Application Support/Blackmagic Design/DaVinci Resolve/Developer/OpenFX`
- **Source EXR plates** in [`assets/nixie/`](../assets/nixie/) (15 files: `base_off.exr`, `delta_0.exr`–`delta_9.exr`, `colon_off.exr`, `colon_delta.exr`, `decimal_off.exr`, `decimal_delta.exr`)

---

## Build & Test

```bash
cd openfx/nixie
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
```

### Custom SDK or Asset Paths

```bash
cmake -B build \
  -DRESOLVE_OFX_SDK_DIR="/path/to/OpenFX" \
  -DNIXIE_SOURCE_ASSETS_DIR="/path/to/exr/dir"
cmake --build build -j
```

### Verify Zero External Dynamic Dependencies

```bash
otool -L build/NixieTube.ofx.bundle/Contents/MacOS/NixieTube.ofx
```

The binary should link only against standard macOS system frameworks/libraries (`Metal`, `Foundation`, `libz`, `libc++`, `libSystem`).

---

## Install into DaVinci Resolve

From `openfx/nixie/`:

```bash
./tools/install.sh
```

Or via CMake:

```bash
cmake --build build --target install_ofx
```

This copies `build/NixieTube.ofx.bundle` into `/Library/OFX/Plugins/NixieTube.ofx.bundle` (prompting for `sudo` if `/Library/OFX/Plugins` is root-owned). Restart DaVinci Resolve after installing.

---

## Architecture Overview

| File(s) | Responsibility |
| --- | --- |
| `src/NixieTubePlugin.cpp` | OpenFX 1.4 entry point exporting all three plugins (`Nixie Tube`, `Nixie Clock`, `Nixie Date`) in both Generator and Filter contexts, parameter definitions, and host render dispatch. |
| `src/AssetLoader.cpp` | Loads 16-bit half-float EXRs via vendored `tinyexr` (`third_party/`), auto-crops custom uncropped directories to match bundled bounds, and caches decoded textures across all three plugins. |
| `src/DigitAnimator.cpp` | Stateless cross-fade computation (`Linear`, `Smoothstep`, `Physical Nixie` curves; frame/second durations; alignment modes). |
| `src/TimeDateAnimator.cpp` | Continuous base-60 clock/stopwatch interpolation and proleptic Gregorian calendar date interpolation (28/29/30/31-day months and leap years). |
| `src/PowerFlicker.cpp` | Deterministic, scrub-safe warmup/cooldown envelopes, tube stagger, ignition sputter, steady flicker, and aging grit. |
| `src/Layout.cpp` | Slot layout and normalized coordinates for tubes, NE-2 separators, and auto-fitted bezel windows. |
| `src/MetalFrame.cpp` | Procedural cast-metal bezel geometry, bevel lighting, crinkle patina, circular slotted screws, red pointers, and shadows shared across CPU and Metal paths. |
| `src/ColorTransform.cpp` | Output color transforms (AgX-inspired Rec.709/sRGB display roll-off and exact linear/DWG/ACES gamut matrices). |
| `src/CpuRenderer.cpp` | Reference multi-threaded CPU renderer and quarter-res linear HDR bloom. |
| `src/MetalKernel.mm` | Metal GPU compute pipeline matching `CpuRenderer` (verified by `test_metal_parity`). |
| `tools/pack_assets.py` | Build-time script that tightly crops source 4K EXRs to their non-empty alpha bounding box and writes lossless half-float ZIP EXRs into the bundle's `Contents/Resources/assets/`. |

### Test Suite (`ctest`)

- `test_assets` — Bundled EXR loading, custom directory fallback, and uncropped auto-crop parity.
- `test_animator` — Counter modes, cross-fade curves, and alignment determinism.
- `test_time_date` — Base-60 clock rollovers, 12h/24h/stopwatch modes, and leap-year Gregorian dates.
- `test_power_flicker` — Warmup/cooldown timing, stagger, sputter, and seed determinism.
- `test_color` — Display-referred roll-off and scene-referred 3×3 gamut transforms.
- `test_layout` — Multi-tube and separator positioning and bounding geometry.
- `test_cpu_renderer` — Additive synthesis, bloom, compositing, and metal bezel rendering.
- `test_metal_parity` — GPU vs. CPU numerical parity across rendering, bloom, color transforms, and metal bezel shading.
