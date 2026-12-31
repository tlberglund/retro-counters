# Proposal

## Why

The current Nixie OpenFX plugin supports numeric counters and per-digit overrides, but editors creating clocks, stopwatches, countdown timers, or calendar date sequences cannot easily animate base-60 time rollovers, leap-year-accurate Gregorian dates, or render the newly created NE-2 neon colon and decimal separator plates (`colon_off.exr`, `colon_delta.exr`, `decimal_off.exr`, `decimal_delta.exr`). Adding dedicated **Nixie Clock** and **Nixie Date** plugins inside the existing single `.ofx.bundle`—incorporating the direct unit-keyframing and rollover lessons proven in the sibling `Retro Rotary Clock.setting` and `Retro Rotary Date.setting` generators—brings full numeric, time, and calendar coverage to Resolve with zero duplicated assets or Inspector bloat.

## What Changes

- Package the 4 new camera-matched NE-2 neon separator plates (`colon_off.exr`, `colon_delta.exr`, `decimal_off.exr`, `decimal_delta.exr`) alongside the 11 IN-8 digit EXRs inside `NixieTube.ofx.bundle/Contents/Resources/assets/`, cropped horizontally to their narrow bulb bounding box while preserving the exact vertical crop of the digit tubes for automatic physical alignment.
- Generalize the layout, CPU renderer, and Metal GPU renderer from homogeneous digit rows to heterogeneous slot sequences (`DigitTube`, `ColonBulb`, `DecimalBulb`, `BlankGap`) with configurable `Separator Spacing`, sharing the exact same bloom, AgX/scene-referred color pipeline, and premultiplied glass compositing.
- Register two new dedicated plugins inside the single `NixieTube.ofx.bundle` (each in both Generator and Filter contexts, preserving existing `com.nixie.NixieTubeGenerator` / `com.nixie.NixieTube` IDs unchanged):
  - **Nixie Clock** (`com.nixie.NixieClockGenerator` / `com.nixie.NixieClock`): Directly keyframeable `Hours`, `Minutes`, `Seconds`, and `Milliseconds` (linearly combined into continuous total seconds for exact forward/backward rollover and carry), optional `Auto-Tick Rate` (live ticking/countdown without a second keyframe), independent `Show Hours` / `Show Minutes` / `Show Seconds` toggles, `Fractional Seconds Digits` (`0`–`3` with NE-2 decimal bulb), `Hours Mode` (`24-Hour (00-23)`, `12-Hour (01-12)`, `Stopwatch (00-99)`), `Leading Zeros`, NE-2 `Colon Mode` (`Steady On`, `Blink 1 Hz`, `Pulse 1 Hz`, `Off`), and `Step at Keyframes`.
  - **Nixie Date** (`com.nixie.NixieDateGenerator` / `com.nixie.NixieDate`): Directly keyframeable `Year`, `Month`, and `Day` with continuous leap-year-accurate Gregorian calendar day interpolation (handling 28/29/30/31-day months and Dec ↔ Jan year rollover forward or backward), independent `Show Year` / `Show Month` / `Show Day` toggles, `Date Order` (`Y-M-D`, `M-D-Y`, `D-M-Y`), `Year Format` (`4-Digit (YYYY)`, `2-Digit (YY)`), `Separator Style` (`Decimal Dot (.)`, `Colon (:)`, `Space`), `Leading Zeros`, and `Step at Keyframes`.
- Apply the existing stateless, scrub-safe cross-fade engine (`Fade Units`, `Fade Duration`, `Fade Curve`, `Fade Alignment`) across all Clock and Date digit tubes (and smooth transitions for blinking/pulsing colons and `Display Power`).

## Capabilities

### New Capabilities
- `time-and-date-animation`: Directly keyframeable Clock/Time (base-60 rollover, 24h/12h/Stopwatch, fractional seconds, live auto-tick, NE-2 colon blink/pulse) and Gregorian Calendar Date (leap-year accurate continuous day rollover, configurable order/year-digits/visibility/separators) slot evaluation and stateless cross-fade animation.

### Modified Capabilities
- `nixie-tube-renderer`: Extend EXR asset packing/loading to include the 4 NE-2 separator plates (`colon_off`, `colon_delta`, `decimal_off`, `decimal_delta`, optional in custom directories with bundled fallback) and extend multi-tube layout and CPU/Metal synthesis to render heterogeneous digit and separator slots with `Separator Spacing`.
- `ofx-color-and-host-integration`: Register `Nixie Clock` and `Nixie Date` alongside `Nixie Tube` (each in both Generator and Filter contexts) from the single self-contained `NixieTube.ofx.bundle`, sharing the asset cache and Metal texture caches.

## Impact

- **Asset pipeline**: Updates `tools/pack_assets.py`, `CMakeLists.txt`, and `src/AssetLoader.h/.cpp` to pack, validate, load, and cache the 4 NE-2 separator EXRs (15 total plates).
- **Layout & Renderers**: Extends `src/Layout.h/.cpp`, `src/CpuRenderer.h/.cpp`, and `src/MetalKernel.h/.mm` to render heterogeneous slot arrays (`kMaxSlots = 16`) with a second `MTLTextureType2DArray` (`4` separator slices, ~5.8 MB VRAM).
- **Animation**: Adds `src/TimeDateAnimator.h/.cpp` for Gregorian calendar math, continuous time/date rollover, colon blink/pulse modulation, and stateless cross-fade slot weight evaluation.
- **OpenFX entry points**: Updates `src/NixieTubePlugin.h/.cpp` to export 6 OFX plugins (`Nixie Tube`, `Nixie Clock`, `Nixie Date` × Generator/Filter) from `NixieTube.ofx.bundle` and updates `README.md`.
- **Tests**: Adds unit tests for Clock/Date rollover, leap years, slot layout, separator asset loading, CPU rendering, and Metal-vs-CPU parity with NE-2 separators.
