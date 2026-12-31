# Spec Delta

## Purpose

Defines DaVinci Resolve OpenFX 1.4 host integration across Generator and Filter contexts, premultiplied-alpha glass compositing, selectable display-referred and scene-referred output color spaces, and self-contained macOS bundle packaging.

## ADDED Requirements

### Requirement: Dual OpenFX Generator and Filter context support
The plugin SHALL register in both `Generator` and `Filter` OpenFX contexts so users can place it directly onto a DaVinci Resolve Edit timeline as a standalone generator or apply it to a clip, Adjustment Clip, or Fusion node as an effect.

#### Scenario: Standalone Generator usage
- **WHEN** the user places the plugin on an empty video track as a Generator
- **THEN** the plugin renders the nixie tubes over a transparent RGBA background (`A = 0` outside the tubes)

#### Scenario: Filter compositing over input clip
- **WHEN** the user applies the plugin to a clip in `Filter` context with `Composite Over Input` enabled
- **THEN** the plugin composites the rendered nixie tubes over the input clip using premultiplied-alpha Over blending

#### Scenario: Filter tubes-only alpha output
- **WHEN** the user applies the plugin in `Filter` context with `Composite Over Input` disabled
- **THEN** the plugin outputs only the rendered nixie tubes and their alpha channel, ignoring the input clip pixels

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
