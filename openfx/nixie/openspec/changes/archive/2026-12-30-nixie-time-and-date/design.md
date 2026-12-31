# Design

## Context

See [proposal.md](proposal.md) for motivation and [specs/time-and-date-animation/spec.md](specs/time-and-date-animation/spec.md) for behavioral requirements.

Inspection of `../assets/` and the sibling Fusion generators (`../Retro Rotary Clock.setting`, `../Retro Rotary Date.setting`, `../README.md`) established key physical and UX facts:
- The 4 new NE-2 neon separator plates (`colon_off.exr`, `colon_delta.exr`, `decimal_off.exr`, `decimal_delta.exr`) are rendered in Blender Cycles with the exact same `1440 x 2160` camera, studio lighting, and `lin_rec709_scene` half-float ZIP format as the 11 IN-8 digit plates (`0` NaNs/Infs/negatives):
  - Digit union alpha bbox: `x=[401..1038], y=[98..2116]` -> packed `654 x 2035` (`y=[90..2124]`, 8 px margin).
  - Colon alpha bbox: `x=[638..801], y=[547..1423]`, `maxRGB=(48.22, 7.16, 0.43)`.
  - Decimal alpha bbox: `x=[638..801], y=[1057..1442]`, `maxRGB=(47.75, 7.13, 0.46)`.
- The sibling `.setting` generators proved two critical editor UX lessons:
  1. **Direct unit keyframing beats Start/End/Progress sliders**: Editors want to keyframe `Hours`/`Minutes`/`Seconds`/`Milliseconds` or `Year`/`Month`/`Day` directly at timeline beats and have the plugin interpolate continuous total time or real Gregorian calendar days across rollovers.
  2. **Separate Counter / Clock / Date generators beat one mega-plugin**: Each generator appears directly in Resolve's Edit **Generators** bin (`Nixie Tube`, `Nixie Clock`, `Nixie Date`) with a focused, zero-clutter Inspector.

## Goals / Non-Goals

**Goals:**
- Export 3 focused plugins (`Nixie Tube`, `Nixie Clock`, `Nixie Date`) × 2 contexts (Generator + Filter) = 6 OFX entry points from the single `NixieTube.ofx.bundle`, keeping `com.nixie.NixieTubeGenerator` and `com.nixie.NixieTube` 100% backward-compatible.
- Reuse 100% of the existing AgX/scene-referred color pipeline, linear bloom pass, Metal/CPU render infrastructure, and `AssetCache` with minimal VRAM overhead (~5.8 MB for all 4 separator layers).
- Preserve exact Blender camera-calibrated vertical alignment between IN-8 digit tubes and NE-2 colon/decimal bulbs automatically.

**Non-Goals:**
- Text month wheels (`JAN–DEC`) — unlike rotary drums, IN-8 Nixie tubes are strictly numeric `0–9` with NE-2 dot/colon separators.
- Adding decimal places / thousands separators to the numeric `Nixie Tube` Counter plugin (the generalized `SlotKind::DecimalBulb` architecture makes that trivial as a future change, keeping this change tightly scoped to Time and Date).
- Warmup/cooldown and procedural flicker (tracked separately in `nixie-warmup-and-flicker`).

## Decisions

### 1. Three Dedicated Plugins Inside One `.ofx.bundle`
- **Decision**: Register 6 distinct CRTP `OFX::PluginFactoryHelper<T>` subclasses in `OFX::Plugin::getPluginIDs()`:
  - `com.nixie.NixieTubeGenerator` (Generator, label `"Nixie Tube"`, grouping `""`) & `com.nixie.NixieTube` (Filter, label `"Nixie Tube"`, grouping `"Nixie"`) — existing counter/manual/per-digit plugin unchanged.
  - `com.nixie.NixieClockGenerator` (Generator, label `"Nixie Clock"`, grouping `""`) & `com.nixie.NixieClock` (Filter, label `"Nixie Clock"`, grouping `"Nixie"`).
  - `com.nixie.NixieDateGenerator` (Generator, label `"Nixie Date"`, grouping `""`) & `com.nixie.NixieDate` (Filter, label `"Nixie Date"`, grouping `"Nixie"`).
- **Rationale**: Matches DaVinci Resolve's requirement that Generator-only IDs register exclusively as `eContextGenerator` with empty grouping to appear cleanly in **Edit -> Effects -> Toolbox -> Generators**, matches the user's `Retro Rotary Counter/Clock/Date` workflow, preserves existing project compatibility, and shares one binary + one asset bundle + one GPU texture cache.
- **Alternatives considered**: Adding `Clock` and `Date` into `Nixie Tube`'s `Mode` dropdown. Rejected because it would bloat one Inspector with ~40 parameters, force mode-switching every time you drop a clock or date on the timeline, and complicate hiding/showing dozens of mode-specific params.

### 2. Camera-Aligned Vertical Cropping for NE-2 Separator EXRs
- **Decision**: Update `tools/pack_assets.py` to pack all 15 EXRs (`11` digit layers + `4` separator layers):
  - Compute the digit union bbox `(dx0, dy0, dx1, dy1)` with 8 px margin -> `654 x 2035` (`y = [90..2124]`).
  - Compute the separator horizontal union X bbox `(sx0, sx1)` across `colon_off`, `colon_delta`, `decimal_off`, `decimal_delta` with 8 px margin -> `180 px` wide (`x = [630..809]`), **while cropping vertically to the exact same `y = [90..2124]` (`2035 px` tall)**!
  - In `TubeAssetSet` (`src/AssetLoader.h/.cpp`), store `sepWidth`, `sepHeight`, `bool hasSeparators`, and `std::array<std::vector<uint16_t>, 4> sepLayersHalf` (0=`colon_off`, 1=`colon_delta`, 2=`decimal_off`, 3=`decimal_delta`).
  - For custom asset folders: if all 4 separator EXRs exist with matching dimensions to the custom digit EXRs, auto-crop them using the same horizontal-tight + digit-matched-vertical rule. If any separator EXR is absent in a custom folder, seamlessly populate `sepLayersHalf` from the bundled default assets so existing 11-file custom folders remain 100% compatible.
- **Rationale**: Keeping identical vertical bounds means placing a separator slot with the same `[y0, y1]` as digit tubes aligns the colon dots and baseline decimal bulb at the exact Blender-rendered height with zero magic vertical-offset constants, while the narrow `180 px` width keeps VRAM to `180 * 2035 * 8 * 4 ≈ 5.8 MB`!

### 3. Heterogeneous Slot Layout and Renderer Generalization
- **Decision**: Generalize `Layout` and `RenderParams` from `kMaxDigits = 12` homogeneous tubes to `kMaxSlots = 16` typed slots:
  ```cpp
  enum class SlotKind : int {
      DigitTube   = 0, // digitLayers[0] + sum(w[0..9] * digitLayers[1..10])
      ColonBulb   = 1, // sepLayers[0]   + w[0] * sepLayers[1]
      DecimalBulb = 2, // sepLayers[2]   + w[0] * sepLayers[3]
      BlankGap    = 3, // no pixels rendered; reserves horizontal gap width
  };
  ```
- `LayoutParams` accepts `std::array<SlotKind, kMaxSlots> slotKinds`, `int slotCount`, `sepWidth`, `sepHeight`, `tubeSpacing` (gap between adjacent `DigitTube`s as fraction of digit width), and `separatorSpacing` (gap on each side of a separator slot, or width of `BlankGap`).
- `CpuRenderer` and `MetalKernel` iterate `slot = 0..slotCount-1`:
  - In `MetalKernel.mm`, upload `sepLayersHalf` as a second `MTLTextureType2DArray` (`MTLPixelFormatRGBA16Float`, 4 slices, cached alongside `assetTextures` per `(device, cacheKey)`). Bind `digitLayers [[texture(0)]]`, `sepLayers [[texture(1)]]`, shifting `linearTex` to `[[texture(2)]]` in `NixieSynthesizeKernel`.
  - Existing `Nixie Tube` (Counter) simply populates `slotCount = digitCount` with `SlotKind::DigitTube`, keeping 100% identical behavior and layout!

### 4. Clock and Date Animation Math (`src/TimeDateAnimator.h/.cpp`)
- **Clock (`ClockAnimator`)**:
  - **Continuous total seconds**: Because `H*3600 + M*60 + S + ms*0.001` is a linear combination, linearly interpolating keyframed `DoubleParam` tracks `(H, M, S, ms)` produces exact linear total-seconds interpolation across all minute/hour/day boundaries!
  - If `Auto-Tick Rate != 0.0`, add `autoTickRate * ((time - tickStartFrame) / fps)` (integrating `autoTickRateTrack` if keyframed, matching Counter's rate integration!).
  - When `Step at Keyframes` is enabled, step `(H, M, S, ms)` at the union of all 4 tracks' keyframe timestamps.
  - Quantize to the finest displayed unit (`0.001s` for 3 fractional digits, `0.01s` for 2, `0.1s` for 1, `1s` for `Show Seconds`, `60s` for `Show Minutes`, `3600s` for `Show Hours`), normalize negative/modulo wrap cleanly:
    - `24-Hour`: `hours = floorMod(totalHours, 24)` (`00..23`)
    - `12-Hour`: `h12 = floorMod(totalHours, 12); hours = (h12 == 0) ? 12 : h12` (`01..12`)
    - `Stopwatch`: `hours = abs(totalHours) % 100` (`00..99`)
  - Leading zeros: apply `Leading Zeros` only to the **leftmost visible unit** (e.g. ` 9:05:00` when off vs `09:05:00` when on; minutes, seconds, and fractional digits after a colon/decimal always keep zero padding so `9:05` never turns into `9: 5`!).
  - **Colon modulation** (`ColonMode`):
    - `SteadyOn`: `w = 1.0`
    - `Off`: `w = 0.0`
    - `Blink1Hz`: square wave toggled at 0.5s boundaries (`frac(totalSec) < 0.5 ? 1.0 : 0.0`, smoothly cross-faded through the plugin's fade engine or crisp 2-frame transition so it doesn't strobe harshly)
    - `Pulse1Hz`: smooth raised cosine `0.5 + 0.5 * cos(2 * pi * totalSec)`
- **Date (`DateAnimator`)**:
  - Use Howard Hinnant's exact civil/days Gregorian algorithms (`daysFromCivil(y, m, d)` and `civilFromDays(z)` — exact for all proleptic Gregorian years including 4/100/400 leap-year rules) directly mirroring `Retro Rotary Date.setting`:
    - `TM = year * 12.0 + (month - 1.0)`
    - When `Show Day` is enabled: `mi = floor(TM)`, `fm = TM - mi`, `J = mi2j(mi) + fm * (mi2j(mi + 1) - mi2j(mi)) + (day - 1.0)` -> `civilFromDays(floor(J + 1e-9))` (or `ceil` when moving backward? Notice `floor(J + 1e-6)` gives exact integer day at every keyframe `J = exact_int`, and steps monotonically through every calendar day both forward and backward!).
    - When `Show Day` is disabled and `Show Month` is enabled: evaluate `(year, month)` directly from `floor(TM + 1e-6)`.
    - When only `Show Year` is enabled: evaluate `year` directly from `floor(year + 1e-6)`.
  - Build visible slot sequence from `Date Order` (`Y-M-D`, `M-D-Y`, `D-M-Y`), `Year Format` (`YYYY` 4 tubes / `YY` 2 tubes), `Show Year`/`Show Month`/`Show Day`, inserting `DecimalBulb`, `ColonBulb`, or `BlankGap` only *between* adjacent visible units.
- **Shared Cross-Fade Reuse**:
  - Factor the proven stateless `invCurve` per-slot cross-fade solver from `DigitAnimator` into a reusable helper so Counter, Clock, and Date all share the exact same `Fade Units`, `Fade Duration`, `Fade Curve` (`Linear`, `Smoothstep`, `Physical Nixie`), `Fade Alignment` (`Finish at Change`, `Centered`, `Start at Change`), and keyframeable `Display Power` behavior!
  - All numeric parameters on `Nixie Clock` and `Nixie Date` set `setAnimates(true)`.

## Risks / Trade-offs

- **Resolve `OFXPluginCacheV2.xml` refresh with 6 plugins** -> Adding 4 new plugin IDs to `NixieTube.ofx.bundle` updates the binary's `mtime`/`size`, which Resolve detects automatically on next launch to re-scan all 6 entry points. **Mitigation**: Verify `OfxGetNumberOfPlugins() == 6` via `ctypes.CDLL` in build verification and check `OFXPluginCacheV2.xml` during Resolve testing.
- **Fast fractional seconds (`Fractional Seconds Digits = 2` or `3`) with long `Fade Duration`** -> At 100 Hz or 1000 Hz, the hundredths/thousandths tubes change every frame, so sampling every exact tick would hit the 512-sample cap. **Mitigation**: Cap candidate sampling cleanly (matching Counter's existing `kMaxSamplePoints` safeguard) so 4K playback stays real-time even with millisecond stopwatches.
- **NE-2 separator peak radiance (`R ~ 48` vs digit `R ~ 28`)** -> The smaller NE-2 glass bulbs peak slightly brighter in raw linear EXR (`48.2` vs `27.9`). Under AgX tone-mapping both roll off cleanly to warm incandescent neon cores, and `Filament Brightness` scales both uniformly; if needed later, an optional `Separator Brightness` trim can be tuned, though matching Blender's physical lighting is the best default.
