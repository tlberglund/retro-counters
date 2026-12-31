# Spec Delta

## Purpose

Defines stateless per-tube power-on warmup sequences, power-off cooldown discharge curves, ignition/extinguish stagger, and deterministic procedural flicker layered over additive linear HDR nixie emission without requiring additional EXR assets.

## ADDED Requirements

### Requirement: Dedicated warmup sequence on power-on
When `Display Power` transitions from off (`false`) to on (`true`), the plugin SHALL modulate each tube's linear emission weights using a configurable `Warmup Duration` (expressed in the selected `Fade Units`: `Frames` or `Seconds`) with cold-cathode strike behavior, rather than reusing the digit cross-fade duration.

#### Scenario: Warmup rises from dark to full emission
- **WHEN** `Display Power` transitions from off to on at frame `24` with `Warmup Duration` set to `18` frames and `Tube Stagger` set to `0`
- **THEN** before frame `24` all tube emission weights are `0.0`, during the warmup window weights rise from `0.0` through partial ember intensity (with optional ignition sputter/overshoot), and once warmup completes all illuminated tubes settle at `1.0`

#### Scenario: Zero warmup duration powers on immediately
- **WHEN** `Warmup Duration` is `0` and `Tube Stagger` is `0`
- **THEN** illuminated tubes jump to `1.0` immediately on the power-on frame

### Requirement: Dedicated cooldown sequence on power-off
When `Display Power` transitions from on (`true`) to off (`false`), the plugin SHALL attenuate each tube's linear emission weights over a configurable `Cooldown Duration` using an exponential capacitor-discharge curve that drops quickly at first and trails out through a soft warm amber afterglow before reaching `0.0`.

#### Scenario: Exponential cooldown decay
- **WHEN** `Display Power` transitions from on to off at frame `100` with `Cooldown Duration` set to `24` frames and `Tube Stagger` set to `0`
- **THEN** emission intensity at the midpoint (frame `112`) is strictly less than `0.5` (characteristic of exponential decay rather than linear fade), remains smoothly above `0.0` during the tail, and reaches `0.0` by frame `124`

#### Scenario: Zero cooldown duration powers off immediately
- **WHEN** `Cooldown Duration` is `0` and `Tube Stagger` is `0`
- **THEN** emission drops to `0.0` immediately on the power-off frame

### Requirement: Per-tube ignition and extinguish stagger
The plugin SHALL provide a configurable `Tube Stagger` duration and `Stagger Order` (`Random Breakdown`, `Left to Right`, `Right to Left`) so multi-tube displays power on and off with organic per-tube timing offsets instead of robotic unison.

#### Scenario: Left-to-right staggered warmup
- **WHEN** `Digit Count` is `4`, `Stagger Order` is `Left to Right`, and `Tube Stagger` is `6` frames
- **THEN** tube 1 begins warming up immediately on power-on while tubes 2, 3, and 4 begin warming up sequentially later across the 6-frame stagger span

#### Scenario: Deterministic random breakdown stagger
- **WHEN** `Stagger Order` is `Random Breakdown` with a given `Flicker Seed`
- **THEN** each tube receives a distinct, deterministic timing offset within `[0, Tube Stagger]` that remains identical across repeated or out-of-order renders

### Requirement: Ignition sputter confined to warmup
The plugin SHALL provide an `Ignition Sputter` intensity control (`0.0` to `1.0`) that introduces rapid cold-cathode strike micro-flicker and brief ionization overshoot exclusively during the warmup transition without affecting steady-state playback or cooldown.

#### Scenario: Sputter active during warmup only
- **WHEN** `Ignition Sputter` is `0.7` and `Steady Flicker` is `0.0`
- **THEN** tube emission exhibits deterministic multi-strike fluctuations during the warmup window and holds completely steady at `1.0` once warmup completes

#### Scenario: Sputter disabled produces smooth warmup
- **WHEN** `Ignition Sputter` is `0.0`
- **THEN** tube emission increases monotonically during warmup with no sputter dips

### Requirement: Deterministic steady-state procedural flicker and aging grit
The plugin SHALL provide stateless, scrub-safe `Steady Flicker` (continuous electrical shimmer / mains ripple), `Flicker Speed`, `Aging Grit` (occasional brief per-tube micro-dips), and `Flicker Seed` controls computed deterministically from `(time, tubeIndex, seed)` without animated assets.

#### Scenario: Zero flicker preserves exact baseline weights
- **WHEN** `Steady Flicker` is `0.0` and `Aging Grit` is `0.0` on a settled powered-on display
- **THEN** tube emission multiplier equals `1.0` identically on every frame

#### Scenario: Deterministic scrub-safe flicker
- **WHEN** `Steady Flicker` is greater than `0.0` and frame `42` is rendered sequentially or via random-access jump across multiple threads
- **THEN** every render of frame `42` produces the exact same per-tube brightness multipliers, and adjacent tubes vary independently rather than flashing identically

#### Scenario: Flicker never illuminates unlit tubes
- **WHEN** a tube is powered off or blank (`Off` / leading zero disabled) with `Steady Flicker` enabled
- **THEN** all digit weights for that tube remain strictly `0.0`

### Requirement: Continuous rapid power toggling and keyframeable controls
All numeric parameters introduced for warmup, cooldown, stagger, and flicker SHALL be keyframeable in OpenFX, and toggling `Display Power` mid-warmup or mid-cooldown SHALL transition smoothly from the tube's current power level without abrupt popping.

#### Scenario: Power off triggered mid-warmup
- **WHEN** `Display Power` switches back off while a tube is partway through warming up
- **THEN** the tube decays smoothly downward from its current partial intensity rather than jumping instantaneously to `1.0` or `0.0`
