# Tasks

## 1. Stateless Warmup, Cooldown, and Flicker Engine

- [x] 1.1 Implement `src/PowerFlicker.h/.cpp` with `PowerFlickerConfig` (`Warmup Duration`, `Cooldown Duration`, `Tube Stagger`, `Stagger Order`, `Ignition Sputter`, `Steady Flicker`, `Flicker Speed`, `Aging Grit`, `Flicker Seed`) and stateless per-tube power envelope evaluation supporting cold-cathode strike warmup, exponential capacitor-discharge cooldown, per-tube stagger (`Random Breakdown`, `Left to Right`, `Right to Left`), and smooth mid-transition reversals; add `PowerFlicker.cpp` to `nixie_core` in `CMakeLists.txt` and verify `cmake --build build` compiles cleanly.
- [x] 1.2 Implement deterministic procedural flicker inside `PowerFlickerEngine` covering warmup-only `Ignition Sputter` (with subtle ionization overshoot), band-limited `Steady Flicker` plasma shimmer scaled by `Flicker Speed`, and sparse `Aging Grit` micro-dips, ensuring `0.0` multiplier on unlit/powered-off tubes and exact random-access determinism across threads.
- [x] 1.3 Add comprehensive unit tests in `tests/test_power_flicker.cpp` (registered in CTest) verifying warmup rise & overshoot, exponential cooldown curve (`midpoint < 0.5`, exact `0.0` at completion), zero-duration instant switching, all three stagger orders, sputter confinement to warmup, zero-flicker identity, unlit-tube zero guarantee, mid-warmup power-off continuity, and scrub-safe determinism; verify `ctest` passes.

## 2. DigitAnimator & OpenFX Inspector Integration

- [x] 2.1 Integrate `PowerFlickerEngine` with `DigitAnimator` (`src/DigitAnimator.h/.cpp`) so digit cross-fading and `Display Power` warmup/cooldown envelopes operate independently without interfering with `Fade Duration` or `Fade Alignment`, updating existing power-transition tests in `tests/test_animator.cpp` and verifying `ctest` passes.
- [x] 2.2 Add the collapsible `Power & Flicker` parameter group to `src/NixieTubePlugin.cpp` (`Warmup Duration`, `Cooldown Duration`, `Tube Stagger`, `Stagger Order`, `Ignition Sputter`, `Steady Flicker`, `Flicker Speed`, `Aging Grit`, `Flicker Seed`) with all numeric parameters set to `setAnimates(true)` and wired into `render()`, and document the new controls in `README.md`; verify full build, zero warnings, `otool -L` clean, and all CTests pass.

## 3. DaVinci Resolve Visual Verification

- [ ] 3.1 Install the updated `NixieTube.ofx.bundle` via `./tools/install.sh` and verify keyframed `Display Power` warmup (`Off -> On`) and cooldown (`On -> Off`) sequences, per-tube stagger, ignition sputter, steady flicker, aging grit, and smooth mid-warmup power reversals inside DaVinci Resolve on both Generator and Filter contexts.
