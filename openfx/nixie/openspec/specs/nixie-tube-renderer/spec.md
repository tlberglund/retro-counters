# nixie-tube-renderer Specification

## Purpose

Defines the additive linear HDR nixie tube rendering engine, including bundled and custom EXR asset loading, multi-tube spatial layout, look adjustments, optional linear bloom, and GPU/CPU execution parity.

## Requirements

### Requirement: Additive linear HDR tube synthesis
The renderer SHALL synthesize digit tubes in linear Rec.709 space via `base_off.rgb + sum(w_d * delta_d.rgb)` and NE-2 separator slots via `sep_off.rgb + w * sep_delta.rgb`, preserving each slot's alpha strictly from its `*_off.exr` plate.

#### Scenario: Single illuminated digit
- **WHEN** a tube has weight `1.0` for digit `8` and `0.0` for all other digits with default brightness (`1.0`) and ambient (`1.0`)
- **THEN** each tube pixel's linear RGB equals `base_off.rgb + delta_8.rgb` and its alpha equals `base_off.a`

#### Scenario: Cross-fading between two digits
- **WHEN** a tube has weight `0.3` for digit `4` and weight `0.7` for digit `3`
- **THEN** each tube pixel's linear RGB equals `base_off.rgb + 0.3 * delta_4.rgb + 0.7 * delta_3.rgb` and its alpha equals `base_off.a` without double-counting alpha

#### Scenario: Unlit tube (blank)
- **WHEN** all digit weights `w_0..w_9` for a tube are `0.0`
- **THEN** the tube renders `base_off.rgb` and `base_off.a` with zero added filament emission

#### Scenario: Illuminated and dimmed NE-2 separator bulbs
- **WHEN** a colon or decimal slot has emission weight `w` (`0.0` to `1.0`)
- **THEN** each separator pixel evaluates `ambient * sep_off.rgb + brightness * w * sep_delta.rgb` with alpha strictly equal to `sep_off.a`, so an unlit separator (`w = 0.0`) still shows the glass bulb body without emission

### Requirement: Bundled and custom EXR asset loading
The plugin SHALL bundle and load the 11 IN-8 digit EXR files (`base_off.exr` and `delta_0.exr`..`delta_9.exr`) together with the 4 camera-aligned NE-2 separator EXR files (`colon_off.exr`, `colon_delta.exr`, `decimal_off.exr`, `decimal_delta.exr`) by default, and SHALL support loading an alternate asset set from a user-specified directory path.

#### Scenario: Default bundled asset load
- **WHEN** no custom asset directory is configured
- **THEN** the plugin loads all 15 pre-cropped lossless half-float EXR assets (11 digit layers and 4 separator layers sharing the exact same vertical crop bounds) packaged inside the plugin bundle without requiring external file configuration

#### Scenario: Custom asset directory override
- **WHEN** the user specifies a valid directory containing all 11 digit EXRs and all 4 separator EXRs with matching source dimensions
- **THEN** the plugin loads and auto-crops the custom digit and separator assets while preserving vertical camera alignment between tubes and separators

#### Scenario: Custom asset directory with digit-only 11-file set
- **WHEN** the user specifies a valid directory containing only `base_off.exr` and `delta_0.exr`..`delta_9.exr` without separator EXRs
- **THEN** the plugin loads the custom digit tubes and falls back cleanly to the bundled NE-2 separator plates

#### Scenario: Invalid or incomplete custom asset directory
- **WHEN** the user specifies a path that does not exist or is missing any required digit EXR file
- **THEN** the plugin does not crash and falls back cleanly to the bundled default assets

### Requirement: Multi-tube spatial layout controls
The renderer SHALL arrange heterogeneous sequences of digit tubes and separator slots (`DigitTube`, `ColonBulb`, `DecimalBulb`, `BlankGap`) horizontally with user-configurable `Scale`, `Position X`, `Position Y`, `Tube Spacing`, and `Separator Spacing`, using tightly cropped horizontal widths and camera-aligned vertical heights so separators pack naturally between tubes at their exact physical elevation.

#### Scenario: Centered horizontal multi-tube row
- **WHEN** `Digit Count` is `4`, `Position` is centered `(0.5, 0.5)`, and `Tube Spacing` is at its default value
- **THEN** all 4 tubes are arranged evenly side-by-side centered around `(0.5, 0.5)` with consistent visual gaps between adjacent glass envelopes

#### Scenario: Adjusting tube spacing and scale
- **WHEN** the user increases `Tube Spacing` or changes `Scale`
- **THEN** the tubes reposition smoothly around the configured `Position` anchor with filtered resampling and no clipping artifacts inside the output frame

#### Scenario: Heterogeneous digit and separator row centering
- **WHEN** a Clock or Date display contains both digit tubes and narrower NE-2 colon/decimal separator slots
- **THEN** the combined row is auto-centered around `(Position X, Position Y)`, separators render at their natural narrow aspect ratio aligned vertically with the digit tubes, and `Separator Spacing` adjusts gaps adjacent to separators without distorting digit-to-digit gaps

### Requirement: Filament brightness, tube ambient, and linear glow controls
The renderer SHALL provide independent gain controls for `Filament Brightness` (scaling the summed `delta_*` contribution) and `Tube Ambient` (scaling `base_off.rgb`), plus a `Glow / Bloom` intensity control computed in linear HDR space prior to display tone-mapping.

#### Scenario: Adjusting filament brightness independently of glass ambient
- **WHEN** `Filament Brightness` is set to `1.5` and `Tube Ambient` is set to `0.5`
- **THEN** each tube pixel evaluates `0.5 * base_off.rgb + 1.5 * sum(w_d * delta_d.rgb)` while leaving `base_off.a` unchanged

#### Scenario: Linear HDR glow extends softly around illuminated filaments
- **WHEN** `Glow / Bloom` is greater than `0.0` on a tube with an illuminated digit
- **THEN** a soft additive linear halo radiates outward from bright filament pixels, including softly outside the glass alpha boundary, before any display tone-mapping is applied

#### Scenario: Glow disabled has zero spillover
- **WHEN** `Glow / Bloom` is `0.0`
- **THEN** no glow pass runs and pixels outside all tube bounding boxes receive zero contribution

### Requirement: Metal GPU acceleration with CPU fallback
The renderer SHALL execute image synthesis on Apple Silicon GPUs via Metal when invoked with a Metal render context and SHALL provide a multi-threaded CPU fallback producing visually equivalent output.

#### Scenario: Metal GPU render path
- **WHEN** DaVinci Resolve invokes a render with a Metal command queue
- **THEN** the plugin renders the frame using Metal compute kernels and completes within the host command queue without corrupting host state

#### Scenario: CPU render fallback
- **WHEN** the host invokes a render without GPU acceleration
- **THEN** the plugin renders the frame via the multi-threaded CPU processor with matching layout, digit weights, and color output
