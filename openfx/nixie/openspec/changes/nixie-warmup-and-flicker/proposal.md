# Proposal

## Why

Currently, toggling `Display Power` on or off treats power transitions identically to a normal digit cross-fade, which makes multi-tube nixie displays switch on and off in robotic unison without cold-cathode strike behavior, capacitor discharge afterglow, or subtle electrical plasma life. Adding physically-inspired warmup/cooldown sequences and deterministic procedural flicker—built purely on top of the existing additive linear HDR EXR assets—gives editors authentic vintage nixie hardware behavior without requiring any new renders or animated assets.

## What Changes

- Add dedicated **Warmup** (`Off -> On`) and **Cooldown** (`On -> Off`) power transition envelopes triggered whenever `Display Power` is keyframed, using configurable durations (in frames or seconds, matching the plugin's fade units or dedicated durations) with no new EXR assets required.
- Model physically-inspired cold-cathode **Warmup** (breakdown-voltage delay, optional ignition sputter / brief ionization overshoot before settling) and power-supply **Cooldown** (exponential capacitor discharge with lingering warm amber afterglow through AgX highlight roll-off).
- Add configurable **Tube Stagger** (ordered left-to-right or per-tube deterministic breakdown-voltage variation) so tubes ignite and extinguish organically rather than in exact lockstep.
- Add deterministic, scrub-safe **Procedural Flicker** (`Steady Flicker` plasma shimmer / mains hum, `Ignition Sputter` confined to warmup, optional `Aging Grit` micro-dips, and `Flicker Seed`), all computed statelessly from `(time, tubeIndex, seed)` so out-of-order and parallel Resolve renders stay frame-accurate.
- Expose a dedicated **Power & Flicker** parameter group in the OpenFX Inspector (with all numeric parameters keyframeable), cleanly multiplying each tube's linear emission weights before rendering and tone-mapping.

## Capabilities

### New Capabilities
- `tube-power-and-flicker`: Stateless per-tube power-on warmup sequences, power-off cooldown discharge curves, tube ignition/extinguish stagger, and deterministic procedural flicker layered over additive linear HDR nixie emission without additional EXR assets.

### Modified Capabilities
<!-- None; this builds cleanly alongside the existing renderer and digit animation capabilities. -->

## Impact

- **Core animation**: Extends `src/DigitAnimator.h/.cpp` (or adds a composable `src/PowerFlicker.h/.cpp` module applied to `TubeWeights`) to separate power-transition envelopes and deterministic flicker from digit cross-fading.
- **OpenFX UI**: Adds a collapsible `Power & Flicker` parameter group in `src/NixieTubePlugin.cpp` with keyframeable numeric controls; zero changes required to `MetalKernel.mm`, `CpuRenderer.cpp`, or bundled EXR assets.
- **Tests**: Adds deterministic unit tests covering warmup curves, cooldown curves, stagger ordering, ignition sputter, steady-state flicker bounds, rapid power-toggle continuity, and random-access scrubbing.
