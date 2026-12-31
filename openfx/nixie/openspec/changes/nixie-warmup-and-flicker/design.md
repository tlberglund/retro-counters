# Design

## Context

See [proposal.md](proposal.md) for motivation and [specs/tube-power-and-flicker/spec.md](specs/tube-power-and-flicker/spec.md) for behavioral requirements.

In the existing plugin architecture (`nixie-tube-ofx-plugin`), `DigitAnimator::evaluateWeights()` computes per-tube linear weights `weights[tube][0..9]` which are multiplied directly against `delta_0..9.exr` in linear Rec.709 HDR space before bloom and AgX display tone-mapping (`CpuRenderer` and `MetalKernel`). Because `delta_*` already captures both the intense filament core (`R ~ 28`) and the internal glass/mesh bounce (`R ~ 0.34`), multiplying each tube's weights by a scalar linear power/flicker multiplier `M_i(t) >= 0` produces authentic incandescent-to-amber color temperature shifts through AgX and scales internal reflections in lockstep—requiring **zero new EXR assets** and **zero Metal shader changes**.

Currently, `DigitAnimator` handles `Display Power` inside `evaluateTargetDigits()` by returning `-1` (`Off`) when powered off, which causes power transitions to reuse the digit cross-fade duration and curve.

## Goals / Non-Goals

**Goals:**
- Separate power-state transitions (`Warmup` / `Cooldown` / `Stagger`) from digit-to-digit cross-fading so editors can independently tune crisp 4-frame digit swaps alongside dramatic 18-frame power-on warmups and 24-frame capacitor cooldowns.
- Keep evaluation 100% stateless, deterministic, and scrub-safe under DaVinci Resolve's out-of-order multi-threaded rendering.
- Require zero new EXR assets and zero changes to `MetalKernel.mm` or `CpuRenderer.cpp`.

**Non-Goals:**
- Spatial per-pixel cathode crawling / partial-digit plasma ionization shaders (that would require per-digit SDFs or animated EXR sequences; out of scope here).
- Audio synthesis (clicking relays / transformer hum).

## Decisions

### 1. Decouple `Display Power` Envelope from Digit Cross-Fading
- **Decision**: Create a dedicated pure-C++ module `src/PowerFlicker.h/.cpp` (`PowerFlickerEngine`) that evaluates per-tube multipliers `std::array<float, kMaxDigits>` from `powerTrack`, `Warmup Duration`, `Cooldown Duration`, `Tube Stagger`, `Stagger Order`, `Ignition Sputter`, `Steady Flicker`, `Flicker Speed`, `Aging Grit`, and `Flicker Seed`. Update `DigitAnimator` so digit target evaluation ignores `powerTrack` (preserving the underlying digit weights even while powered off) and applies `weights[i][d] *= powerMultiplier[i]` as a final modulation stage (or expose it cleanly in `DigitAnimator::evaluateWeights`).
- **Rationale**: Decoupling means toggling `Display Power` off while a digit is displayed lets that exact digit decay smoothly through cooldown (and toggling power on warms up the currently active digits!) without interfering with `Fade Duration` or `Fade Alignment`. When `Warmup == 0`, `Cooldown == 0`, and `Stagger == 0`, toggling `Display Power` still behaves cleanly as an instant switch.
- **Alternatives considered**:
  - Keeping power transitions inside the digit-change event loop: conflates digit cross-fade duration with warmup/cooldown duration and prevents asymmetric per-tube stagger or overshoot > `1.0`.

### 2. Stateless Per-Tube Power State Machine over Trailing History Window
- **Decision**: For each tube `i`, compute its deterministic stagger offset `offset_i` in `[0, staggerFrames]`:
  - `Left to Right`: `offset_i = (n > 1) ? staggerFrames * (i / (n - 1.0)) : 0.0`
  - `Right to Left`: `offset_i = (n > 1) ? staggerFrames * ((n - 1 - i) / (n - 1.0)) : 0.0`
  - `Random Breakdown`: `offset_i = staggerFrames * hash01(seed, i, 0xA1B2)` (uniform deterministic hash per tube).
- Look back over `[time - maxWindow, time]` where `maxWindow = max(warmupFrames, cooldownFrames) + staggerFrames`, collect exact `powerTrack` transition timestamps shifted by `+offset_i`, and propagate a continuous scalar envelope `level in [0, 1]` across segments (mirroring the `invCurve` continuation pattern already proven in `DigitAnimator`):
  - **Warmup (`0 -> 1` over `warmupFrames`)**: Base curve uses delayed breakdown threshold + smooth S-rise (`smoothstep`), optionally modulated by `ignitionSputter`:
    - 2–3 deterministic strike pulses (`sin` + hashed pulse envelope peaking early in `u in [0.1, 0.7]`) plus a slight ionization overshoot (`+0.15 * sputter` around `u ~ 0.75`) settling cleanly to `1.0` at `u = 1.0`.
  - **Cooldown (`1 -> 0` over `cooldownFrames`)**: Normalized exponential decay `(exp(-k * u) - exp(-k)) / (1 - exp(-k))` with `k = 4.5` (hits `~0.10` at `u = 0.5`, smooth amber tail reaching exact `0.0` at `u = 1.0`).
  - **Mid-transition reversals**: Because segment propagation starts from the tube's current `level` via inverse curve mapping, cutting power mid-warmup decays smoothly from the partial level without popping to `1.0` or `0.0`.

### 3. Deterministic Procedural Flicker Model
- **Decision**: Compute steady-state modulation `F_i(t)` purely as a function of `(tSec = time / fps, tubeIndex, seed)` applied whenever `level_i > 0`:
  - **Steady Flicker (`amount in [0, 1]`)**: Combine a subtle high-frequency mains-hum ripple (incommensurate frequencies around `11.3 Hz` and `23.7 Hz` scaled by `Flicker Speed` so it doesn't alias statically against 24/30/60 fps) with smooth cubic value-noise drift (`1D` hashed lattice noise per tube), centered around `1.0` with amplitude `±0.25 * amount`, clamped `>= 0.05`.
  - **Aging Grit (`grit in [0, 1]`)**: Evaluate deterministic sparse micro-dip windows (hashed cells every ~0.4–1.2s per tube) that trigger brief `2–4` frame voltage sags (`dip` down to `1.0 - 0.65 * grit`) with probability proportional to `grit`.
  - Multiply final tube weight: `finalScale_i = warmupOrCooldownLevel_i * F_i(t)` (so `level_i == 0` stays strictly `0.0`—unlit or blank tubes never flicker!).

### 4. Inspector Organization and Backward-Compatible Defaults
- **Decision**: Add a collapsible `Power & Flicker` group (`grpPowerFlicker`, default closed so the core Inspector stays uncluttered) in `NixieTubePlugin.cpp`:
  - `Warmup Duration` (`DoubleParam`, keyframeable, default `12.0`, range `0..600`) — uses `Fade Units` (`Frames` or `Seconds`)
  - `Cooldown Duration` (`DoubleParam`, keyframeable, default `18.0`, range `0..600`) — uses `Fade Units`
  - `Tube Stagger` (`DoubleParam`, keyframeable, default `4.0`, range `0..300`) — uses `Fade Units`
  - `Stagger Order` (`ChoiceParam`: `Random Breakdown` default, `Left to Right`, `Right to Left`)
  - `Ignition Sputter` (`DoubleParam`, keyframeable, default `0.35`, range `0..1`)
  - `Steady Flicker` (`DoubleParam`, keyframeable, default `0.0`, range `0..1`) — `0.0` by default so existing timelines stay rock-steady unless the user dials in flicker
  - `Flicker Speed` (`DoubleParam`, keyframeable, default `1.0`, range `0.1..5.0`)
  - `Aging Grit` (`DoubleParam`, keyframeable, default `0.0`, range `0..1`)
  - `Flicker Seed` (`IntParam`, keyframeable, default `1`, range `0..99999`)
- Note on `RenderParams` / `MetalKernel`: `weights[i][d]` is already `float` and multiplied directly against `delta_d.rgb` without clamping to `1.0` in the renderer, so warmup ionization overshoot (e.g. `1.15f`) works natively in both CPU and Metal renderers without a single shader edit!

## Risks / Trade-offs

- **Aliasing of high-frequency flicker at 24 fps** -> Pure 60 Hz sine at 24 fps aliases to a 12 Hz strobe (every other frame). **Mitigation**: Use smooth band-limited value noise + incommensurate frequencies well below Nyquist (`~3–9 Hz` scaled by `Flicker Speed`) so 24/25/30/60 fps playback looks organic rather than stroboscopic.
- **Interaction with existing `Display Power` test** -> In `nixie-tube-ofx-plugin`, toggling `Display Power` tested a 4-frame linear cross-fade. **Mitigation**: Keep `PowerFlickerConfig` opt-in / explicit defaults in `AnimationConfig` (or update the power-off test alongside the new `test_power_flicker` test when implementing this change).
