# time-and-date-animation Specification

## Purpose

Defines directly keyframeable Clock/Time (base-60 rollover, 24h/12h/Stopwatch, fractional seconds, live auto-tick, NE-2 colon blink/pulse) and Gregorian Calendar Date (leap-year accurate continuous calendar rollover, configurable order/year-digits/visibility/separators) slot evaluation and stateless cross-fade animation.

## Requirements

### Requirement: Directly keyframeable Clock time units with continuous base-60 rollover
The `Nixie Clock` plugin SHALL expose directly keyframeable numeric `Hours`, `Minutes`, `Seconds`, and `Milliseconds` parameters that combine into continuous total seconds (`H * 3600 + M * 60 + S + ms / 1000`), automatically rolling over and carrying across seconds, minutes, and hours both forward and backward without requiring Start/End or Progress parameters.

#### Scenario: Forward rollover across a minute and hour boundary
- **WHEN** `Hours`, `Minutes`, `Seconds` are keyframed from `(12, 59, 58)` at frame `0` to `(13, 0, 2)` at frame `96` (`24 fps`) with `Step at Keyframes` disabled
- **THEN** the displayed time counts continuously `12:59:58 -> 12:59:59 -> 13:00:00 -> 13:00:01 -> 13:00:02` with clean cross-fades on each changing digit

#### Scenario: Backward countdown rollover
- **WHEN** `Hours`, `Minutes`, `Seconds` are keyframed from `(0, 1, 2)` at frame `0` to `(0, 0, 58)` at frame `96` (`24 fps`) with `Step at Keyframes` disabled
- **THEN** the displayed time counts down `00:01:02 -> 00:01:01 -> 00:01:00 -> 00:00:59 -> 00:00:58`

#### Scenario: Stepped beat jumps in Clock mode
- **WHEN** `Step at Keyframes` is enabled on `Nixie Clock` and time keyframes are set at frame `0` (`09:30:00`) and frame `60` (`14:45:00`)
- **THEN** the display holds `09:30:00` until the cross-fade window leading into frame `60` and transitions directly to `14:45:00` without counting through intervening seconds

### Requirement: Optional live Auto-Tick Rate on Clock
The `Nixie Clock` plugin SHALL provide a keyframeable `Auto-Tick Rate` multiplier (`0.0` default for pure keyframed time; positive values advance in real-time multiples, negative values count down) relative to `Tick Start Frame`, enabling running clocks and countdowns without needing a second keyframe.

#### Scenario: Live real-time 1x clock ticking
- **WHEN** `Hours=12, Minutes=0, Seconds=0`, `Auto-Tick Rate` is `1.0`, `Tick Start Frame` is `0`, and the timeline is at `24 fps`
- **THEN** the clock displays `12:00:00` at frame `0`, `12:00:01` at frame `24`, and `12:01:00` at frame `1440`

### Requirement: Configurable Clock units, Hours Mode, fractional seconds, and NE-2 colon modulation
The `Nixie Clock` plugin SHALL provide independent `Show Hours`, `Show Minutes`, and `Show Seconds` toggles, `Fractional Seconds Digits` (`0`–`3` using the NE-2 decimal bulb), `Hours Mode` (`24-Hour (00-23)`, `12-Hour (01-12)`, `Stopwatch (00-99)`), `Leading Zeros`, and `Colon Mode` (`Steady On`, `Blink 1 Hz`, `Pulse 1 Hz`, `Off`), auto-inserting colons and centering only the visible units.

#### Scenario: Selective unit display with automatic separators
- **WHEN** `Show Hours` is disabled, `Show Minutes` and `Show Seconds` are enabled, and `Fractional Seconds Digits` is `2`
- **THEN** the plugin renders `MM:SS.dd` (6 digit tubes, 1 NE-2 colon bulb, 1 NE-2 decimal bulb) centered horizontally

#### Scenario: 12-Hour mode wraps 0 and 13 cleanly
- **WHEN** `Hours Mode` is `12-Hour (01-12)` and total time crosses midnight (`00:00:00`) or `13:00:00`
- **THEN** hour `0` displays as `12` and hour `13` displays as `01` (or ` 1` when `Leading Zeros` is disabled)

#### Scenario: 1 Hz colon blink and smooth pulse
- **WHEN** `Colon Mode` is `Blink 1 Hz` or `Pulse 1 Hz`
- **THEN** the colon NE-2 emission weight modulates deterministically at 1 Hz with `colon_off.exr` remaining visible when unlit, and `Colon Mode = Off` keeps `colon_delta` weight at `0.0`

### Requirement: Directly keyframeable Gregorian Date with leap-year rollover
The `Nixie Date` plugin SHALL expose directly keyframeable numeric `Year`, `Month`, and `Day` parameters and interpolate continuously across real Gregorian calendar days (accounting for 28/29/30/31-day months, leap years including century rules, and December-to-January year transitions) both forward and backward.

#### Scenario: Leap-year February rollover
- **WHEN** `Year`, `Month`, `Day` are keyframed from `(2024, 2, 28)` to `(2024, 3, 1)` with `Step at Keyframes` disabled
- **THEN** the intermediate frames pass cleanly through `2024.02.29` before reaching `2024.03.01`

#### Scenario: Non-leap-year February rollover
- **WHEN** `Year`, `Month`, `Day` are keyframed from `(2025, 2, 28)` to `(2025, 3, 1)` with `Step at Keyframes` disabled
- **THEN** the display transitions directly from `2025.02.28` to `2025.03.01` without ever displaying `2025.02.29`

#### Scenario: Year-boundary rollover
- **WHEN** `Year`, `Month`, `Day` are keyframed from `(1999, 12, 31)` to `(2000, 1, 1)`
- **THEN** all changing year, month, and day digits cross-fade simultaneously from `1999.12.31` to `2000.01.01`

### Requirement: Configurable Date layout, order, year format, and separators
The `Nixie Date` plugin SHALL provide independent `Show Year`, `Show Month`, and `Show Day` toggles, `Date Order` (`Y-M-D`, `M-D-Y`, `D-M-Y`), `Year Format` (`4-Digit (YYYY)`, `2-Digit (YY)`), `Separator Style` (`Decimal Dot (.)`, `Colon (:)`, `Space`), `Leading Zeros`, and `Step at Keyframes`, automatically adapting separators and centering for any subset of visible units.

#### Scenario: Compact 6-tube US date with decimal bulb separators
- **WHEN** `Date Order` is `M-D-Y`, `Year Format` is `2-Digit (YY)`, `Separator Style` is `Decimal Dot (.)`, and the date is July 20, 1969
- **THEN** the plugin renders `07.20.69` using 6 digit tubes and 2 NE-2 decimal bulbs centered horizontally

#### Scenario: Partial date subset omits unused separators
- **WHEN** `Show Year` and `Show Month` are enabled, `Show Day` is disabled, and `Date Order` is `Y-M-D`
- **THEN** the plugin renders `YYYY.MM` with a single separator between year and month and no trailing separator

### Requirement: Stateless cross-fade parity across Clock and Date displays
Both `Nixie Clock` and `Nixie Date` SHALL support the same stateless, scrub-safe cross-fade engine (`Fade Units`, `Fade Duration`, `Fade Curve`, `Fade Alignment`) and keyframeable `Display Power` as the numeric counter plugin, producing identical per-slot weights regardless of render order or thread concurrency.

#### Scenario: Random-access scrubbing on Clock and Date
- **WHEN** DaVinci Resolve renders any frame directly or out of order across multiple threads during a Clock or Date transition
- **THEN** every digit tube and separator slot computes deterministic weights identical to sequential playback, and unchanged tubes remain steady at `1.0`
