# digit-animation-control Specification

## Purpose

Defines how users configure tube count, drive numeric or per-tube digit values over time, control leading zeros, and animate stateless scrub-safe cross-fades between digit states.

## Requirements

### Requirement: Customizable digit count
The plugin SHALL allow configuring `Digit Count` from `1` to `12` tubes, rendering exactly that many tubes left-to-right from most-significant to least-significant position.

#### Scenario: Changing digit count
- **WHEN** the user sets `Digit Count` to `6`
- **THEN** the plugin renders 6 tubes horizontally, displaying the 6 least-significant digits of the active numeric value (or tubes 1 through 6 in Per-Digit mode)

### Requirement: Leading zeros toggle across numeric modes
The plugin SHALL provide a `Leading Zeros` boolean option applicable to both Manual and Counter modes.

#### Scenario: Leading zeros enabled
- **WHEN** `Digit Count` is `4`, the current integer value is `42`, and `Leading Zeros` is enabled
- **THEN** the tubes target `[0, 0, 4, 2]`

#### Scenario: Leading zeros disabled
- **WHEN** `Digit Count` is `4`, the current integer value is `42`, and `Leading Zeros` is disabled
- **THEN** the two leftmost tubes target blank (`Off`, all digit weights `0.0`) and the remaining tubes target `[4, 2]`

#### Scenario: Value of zero with leading zeros disabled
- **WHEN** `Digit Count` is `4`, the current integer value is `0`, and `Leading Zeros` is disabled
- **THEN** the three leftmost tubes target blank (`Off`) and the rightmost tube targets `0`

### Requirement: Manual keyframed driving mode
In `Manual` mode, the plugin SHALL drive the display from a keyframeable numeric `Value` parameter, with a `Step at Keyframes` toggle and a `Display Power` toggle to blank all tubes.

#### Scenario: Stepped keyframe holding
- **WHEN** `Mode` is `Manual`, `Step at Keyframes` is enabled, keyframe `42` is set at frame `0`, and keyframe `1337` is set at frame `60`
- **THEN** the target value remains `42` for all frames `[0, 59]` and switches to `1337` at frame `60` even if the host interpolates the underlying parameter linearly

#### Scenario: Continuous keyframe interpolation
- **WHEN** `Mode` is `Manual`, `Step at Keyframes` is disabled, keyframe `0` is set at frame `0`, and keyframe `100` is set at frame `100`
- **THEN** the plugin evaluates the host-interpolated value at each frame so the display sweeps continuously from `0` to `100`

#### Scenario: Power off blanks all tubes smoothly
- **WHEN** `Display Power` transitions from enabled to disabled
- **THEN** all tubes target blank (`Off`) and cross-fade out over the configured fade duration

### Requirement: Continuous counter driving mode
In `Counter` mode, the plugin SHALL compute the target numeric value automatically from `Start Value`, signed `Rate` (units per second), `Start Frame` offset, and an optional `Use Stop Value` / `Stop Value` clamp.

#### Scenario: Counting upward at 1 unit per second
- **WHEN** `Mode` is `Counter`, `Start Value` is `0`, `Rate` is `1.0`, `Start Frame` is `0`, and the timeline is at `24 fps`
- **THEN** the target integer value advances by `1` every `24` frames (`0` at frame `0`, `1` at frame `24`, `2` at frame `48`)

#### Scenario: Countdown clamped at stop value
- **WHEN** `Mode` is `Counter`, `Start Value` is `10`, `Rate` is `-1.0`, `Use Stop Value` is enabled, and `Stop Value` is `0`
- **THEN** the display counts down from `10` to `0` and holds at `0` for all subsequent frames

#### Scenario: Frames prior to Start Frame
- **WHEN** the render frame is earlier than `Start Frame`
- **THEN** the target value holds at `Start Value`

### Requirement: Per-Digit driving mode
In `Per-Digit` mode, the plugin SHALL expose an individual keyframeable selector (`Off`, `0` through `9`) for each active tube position up to `Digit Count`.

#### Scenario: Independent tube choreography
- **WHEN** `Mode` is `Per-Digit`, `Digit Count` is `4`, and tubes 1–4 are set to `Off`, `0`, `7`, `Off`
- **THEN** tubes 1 and 4 render unlit, tube 2 renders digit `0`, and tube 3 renders digit `7`

### Requirement: Stateless cross-fade animation in frames or seconds
The plugin SHALL cross-fade each tube independently whenever its target digit changes, using a user-configurable duration expressed in either `Frames` or `Seconds`, a selectable fade curve (`Linear`, `Smoothstep`, `Physical Nixie`), and a selectable `Fade Alignment` (`Finish at Change` default, `Centered`, `Start at Change`), computed deterministically for any requested frame without relying on mutable inter-frame state.

#### Scenario: Cross-fade finishes cleanly on the keyframe by default
- **WHEN** `Fade Alignment` is `Finish at Change` (default), `Fade Units` is `Frames`, `Fade Duration` is `6`, and a tube changes from `4` to `3` at frame `60`
- **THEN** the cross-fade begins at frame `54`, at frame `57` (midpoint, `Linear` curve) weights are `w_4 = 0.5` and `w_3 = 0.5`, and at frame `60` weights reach `w_4 = 0.0` and `w_3 = 1.0` so editing a parked keyframe immediately previews the target digit

#### Scenario: Cross-fade starting at change
- **WHEN** `Fade Alignment` is `Start at Change`, `Fade Units` is `Frames`, `Fade Duration` is `6`, and a tube changes from `4` to `3` at frame `60`
- **THEN** at frame `60` the tube starts transitioning from `4` toward `3`, at frame `63` (midpoint, `Linear` curve) weights are `w_4 = 0.5` and `w_3 = 0.5`, and by frame `66` weights reach `w_4 = 0.0` and `w_3 = 1.0`

#### Scenario: Cross-fade specified in seconds
- **WHEN** `Fade Units` is `Seconds`, `Fade Duration` is `0.25`, and the timeline frame rate is `24 fps`
- **THEN** the effective cross-fade duration equals `6.0` frames

#### Scenario: Unchanged digits remain steady
- **WHEN** the displayed number changes from `42` to `47`
- **THEN** the tens tube keeps `w_4 = 1.0` throughout the transition with no brightness dip while the ones tube cross-fades from `2` to `7`

#### Scenario: Zero fade duration snaps immediately
- **WHEN** `Fade Duration` is `0`
- **THEN** digits switch instantaneously on the transition frame with no intermediate blending

#### Scenario: Deterministic random-access scrubbing
- **WHEN** the host renders frame `63` directly without having rendered frames `60..62`, or renders frames out of order across threads
- **THEN** frame `63` produces the exact same per-digit weights as sequential playback

#### Scenario: Fast transitions faster than fade duration
- **WHEN** a tube changes digit more rapidly than the configured `Fade Duration`
- **THEN** previously active digits continue smoothly decaying over their remaining fade window while newly activated digits fade in, without abrupt weight snapping

#### Scenario: Physical Nixie asymmetric fade curve
- **WHEN** `Fade Curve` is set to `Physical Nixie`
- **THEN** the incoming digit reaches full intensity faster than the outgoing digit decays, simulating gas-discharge ignition and afterglow
