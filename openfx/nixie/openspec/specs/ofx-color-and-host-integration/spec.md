# ofx-color-and-host-integration Specification

## Purpose

Defines DaVinci Resolve OpenFX 1.4 host integration across Generator and Filter contexts, premultiplied-alpha glass compositing, selectable display-referred and scene-referred output color spaces, and self-contained macOS bundle packaging.

## Requirements

### Requirement: Dual OpenFX Generator and Filter context support
The single `NixieTube.ofx.bundle` SHALL register three focused plugins—`Nixie Tube` (counter/manual/per-digit), `Nixie Clock` (time/stopwatch/countdown), and `Nixie Date` (Gregorian calendar dates)—each in both `Generator` (Edit page standalone transparent overlay) and `Filter` (clip / Adjustment Clip / Fusion compositing) OpenFX contexts, preserving existing `com.nixie.NixieTubeGenerator` and `com.nixie.NixieTube` identifiers unchanged.

#### Scenario: Standalone Generator usage
- **WHEN** the user places `Nixie Tube`, `Nixie Clock`, or `Nixie Date` on an empty video track as a Generator
- **THEN** the plugin renders its tubes and separators over a transparent RGBA background (`A = 0` outside tubes/separators)

#### Scenario: Filter compositing over input clip
- **WHEN** the user applies `Nixie Tube`, `Nixie Clock`, or `Nixie Date` to a clip in `Filter` context with `Composite Over Input` enabled
- **THEN** the plugin composites the rendered display over the input clip using premultiplied-alpha Over blending

#### Scenario: Filter tubes-only alpha output
- **WHEN** the user applies any of the three plugins in `Filter` context with `Composite Over Input` disabled
- **THEN** the plugin outputs only the rendered tubes/separators and their alpha channel, ignoring the input clip pixels

#### Scenario: All six OFX entry points share cached assets and GPU textures
- **WHEN** DaVinci Resolve loads `NixieTube.ofx.bundle` and instantiates multiple Nixie Counter, Clock, and Date clips on the same timeline
- **THEN** all instances share the same decoded EXR `AssetCache` and Metal `MTLTextureType2DArray` caches without duplicating EXR decoding or VRAM

### Requirement: Premultiplied glass compositing preserving untouched background
When compositing over an input clip, the plugin SHALL perform premultiplied-alpha Over compositing (`out = fg + bg * (1 - fg.a)`) in linear working space so semi-transparent glass envelopes reveal the background footage and pixels outside the tubes and glow pass through unchanged.

#### Scenario: Background visibility through semi-transparent glass
- **WHEN** a tube is composited over background footage in a region where glass alpha is `0.4`
- **THEN** `60%` of the linearized background radiance passes through beneath the tube's premultiplied glass reflections and filament glow

#### Scenario: Unmodified background outside tube coverage
- **WHEN** a pixel lies outside all tube bounding boxes and has zero glow contribution
- **THEN** the output pixel equals the input clip pixel without tone-mapping or color shift

### Requirement: Output color space selector
The plugin SHALL provide an `Output Color Space` selector supporting display-referred tone-mapped outputs (`Rec.709 (Gamma 2.4)` as default, `sRGB`) and scene-referred HDR pass-through outputs (`Linear Rec.709`, `DaVinci Wide Gamut / Intermediate`, `ACEScg`, `ACEScct`).

#### Scenario: Display-referred Rec.709 tone-mapped output
- **WHEN** `Output Color Space` is `Rec.709 (Gamma 2.4)`
- **THEN** linear HDR tube radiance is compressed with a smooth filmic/AgX highlight roll-off that preserves warm neon-orange saturation and incandescent core desaturation before Rec.709 gamma encoding, rather than hard-clipping individual RGB channels

#### Scenario: Scene-referred HDR pass-through output
- **WHEN** `Output Color Space` is set to `Linear Rec.709`, `DaVinci Wide Gamut / Intermediate`, `ACEScg`, or `ACEScct`
- **THEN** the plugin converts linear Rec.709 tube radiance using the exact 3x3 chromaticity matrix for the target gamut without display tone-mapping, preserves values above `1.0`, and applies the selected transfer encoding

### Requirement: Self-contained macOS OpenFX bundle packaging
The built plugin SHALL package into a standard `NixieTube.ofx.bundle` directory containing the macOS Mach-O `.ofx` binary and all bundled EXR assets with zero non-system runtime dynamic library dependencies.

#### Scenario: Single-bundle installation on macOS
- **WHEN** `NixieTube.ofx.bundle` is copied to `/Library/OFX/Plugins` on an Apple Silicon Mac running DaVinci Resolve
- **THEN** DaVinci Resolve discovers and loads the plugin without missing dylib errors or external asset path configuration
