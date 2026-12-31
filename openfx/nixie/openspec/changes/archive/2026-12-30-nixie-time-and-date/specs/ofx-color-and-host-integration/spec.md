# Spec Delta

## MODIFIED Requirements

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
