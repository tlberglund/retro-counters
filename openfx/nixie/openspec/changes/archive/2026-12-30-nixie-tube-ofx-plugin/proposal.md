# Proposal

## Why

Creating realistic, multi-digit nixie tube counters and displays inside DaVinci Resolve currently requires pre-rendering external 3D sequences or manually assembling dozens of layered clips whenever a number, timing, or digit count changes. By turning the physically-rendered additive EXR nixie tube assets (`base_off.exr` and `delta_0.exr`..`delta_9.exr`) into a native macOS OpenFX plugin, editors can interactively configure digit count, drive numbers manually or as continuous counters, and animate smooth cross-fades directly on the Resolve timeline in real time.

## What Changes

- Create a self-contained macOS OpenFX 1.4 plugin bundle (`NixieTube.ofx.bundle`) targeting DaVinci Resolve on Apple Silicon (`arm64`) with Metal GPU acceleration and a multi-threaded CPU fallback.
- Bundle pre-cropped, lossless 16-bit half-float EXR assets (`base_off.exr` and `delta_0.exr`..`delta_9.exr`) directly inside the plugin bundle, with an optional custom asset directory override.
- Register the plugin in both OpenFX **Generator** (standalone RGBA with transparent background) and **Filter** (premultiplied Over compositing onto an input clip, with an optional tubes-only alpha output) contexts.
- Implement three digit control modes—**Manual** (keyframeable numeric value with optional keyframe stepping so beats hold steady without double-keyframing), **Counter** (start value, signed rate per second, optional stop clamp, and start offset), and **Per-Digit** (individual `Off` / `0–9` tube control)—with customizable digit count (1–12) and a `Leading Zeros` toggle across numeric modes.
- Implement a stateless, scrub-safe cross-fade animation engine configurable in either **Frames** or **Seconds** with selectable fade curves (`Linear`, `Smoothstep`, `Physical Nixie`).
- Implement an **Output Color Space** selector supporting both display-referred tone-mapped outputs (`Rec.709 (Gamma 2.4)`, `sRGB`) with soft filmic/AgX highlight roll-off and scene-referred HDR pass-through outputs (`Linear Rec.709`, `DaVinci Wide Gamut / Intermediate`, `ACEScg`, `ACEScct`).
- Provide layout and look controls (`Scale`, `Position X/Y`, `Tube Spacing`, `Filament Brightness`, `Tube Ambient`, and optional linear `Glow / Bloom`).

## Capabilities

### New Capabilities
- `nixie-tube-renderer`: Additive linear HDR multi-tube rendering from bundled or custom EXR assets, bounding-box cropping, multi-tube layout and look controls, optional linear bloom, and Metal GPU / CPU execution.
- `digit-animation-control`: Customizable digit count, Manual/Counter/Per-Digit driving modes, leading-zero formatting, keyframe-stepped value resolution, and stateless cross-fade weight evaluation in frames or seconds.
- `ofx-color-and-host-integration`: OpenFX 1.4 Generator and Filter context registration for DaVinci Resolve on macOS, premultiplied-alpha glass compositing, selectable display-referred and scene-referred color space output transforms, and zero-external-dylib bundle packaging.

### Modified Capabilities
<!-- None; this is a new plugin with no existing capabilities. -->

## Impact

- **New codebase**: CMake build system, C++/Objective-C++ OpenFX plugin sources, Metal compute shaders, asset-cropping packaging script, and unit tests for digit/cross-fade math and color transforms in this repository.
- **Assets**: Source EXRs from `../assets/` (`base_off.exr`, `delta_0.exr`..`delta_9.exr`) will be cropped to the tube bounding box and packaged into `NixieTube.ofx.bundle/Contents/Resources/assets/`.
- **Dependencies**: Links against DaVinci Resolve's OpenFX 1.4 C++ Support library, macOS system frameworks (`Metal`, `Foundation`), system `libz`, and a vendored single-header EXR loader (`tinyexr`) so the built `.ofx` binary has zero third-party runtime dylib dependencies.
- **Installation target**: `/Library/OFX/Plugins/NixieTube.ofx.bundle` for DaVinci Resolve on macOS.
