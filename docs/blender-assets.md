# Blender & EXR Asset Pipeline

The 3D models, vector references, and pre-rendered linear EXR plates live under [`blender/`](../blender/) and [`assets/nixie/`](../assets/nixie/).

---

## Blender Source Scenes (`blender/`)

| File | Description |
| --- | --- |
| `blender/in8_nixie_tube.blend` | Photorealistic Cycles model of a Soviet **IN-8** Nixie tube (shortened by 3 mm for tighter framing), including the blown glass envelope with top exhaust tip, hexagonal anode mesh cage, stacked cathode digit wireframes `0`–`9` traced from vector references, ceramic insulators, and bottom pins. |
| `blender/ne2_neon_separators.blend` | Sub-miniature **NE-2** neon indicator bulbs for the **colon** (`:`) and baseline **decimal point** (`.`), sharing the exact orthographic/telephoto camera, studio lighting, glass shader, and neon plasma shaders of `in8_nixie_tube.blend` so they composite seamlessly beside the IN-8 tubes. |
| `blender/cold_war_rotary_counter.blend` | Photorealistic reference Blender model and animated rig of a 1950s/60s Cold-War rotary number wheel with housing, drive gear, shaft, and bezel (served as the visual design reference for the Fusion-native `Retro Rotary` generators). |
| `blender/references/digits.vectorcraft` & `digits.ai` | Original vector digit shapes (on the `References` layer, one named object per digit `0`–`9`) used to construct the IN-8 cathode wireframes. |

---

## Additive Linear HDR EXR Pipeline (`assets/nixie/`)

Instead of rendering 100 transition clips or baking fixed display gamma into PNGs, the Nixie OpenFX suite synthesizes any digit state and cross-fade in real time from **15 lossless 16-bit half-float ZIP Linear Rec.709 RGBA EXR plates** (`1440×2160`):

### IN-8 Digit Plates (11 files)
- `base_off.exr` — The unlit IN-8 tube under studio lighting (glass reflections, hexagonal mesh, stacked dark cathode wires, pins, and alpha silhouette).
- `delta_0.exr` – `delta_9.exr` — Pure additive light contributions (`lit_digit_N - base_off`) for each cathode filament, including its orange neon plasma halo, internal reflections off the glass wall, and warm scatter onto the surrounding mesh and neighboring cathodes.

### NE-2 Separator Plates (4 files)
- `colon_off.exr` / `colon_delta.exr` — Pair of stacked NE-2 neon bulbs (unlit base + additive glow delta).
- `decimal_off.exr` / `decimal_delta.exr` — Baseline NE-2 neon bulb (unlit base + additive glow delta).

### Why Additive Linear Deltas?

In linear light, light transport is strictly additive. Any cross-fade between digit $A$ (weight $w_A$) and digit $B$ (weight $w_B$) is physically exact:

$$\text{Pixel}_{\text{linear}} = \text{ambient} \cdot \text{base\_off} + \text{brightness} \cdot \bigl(w_A \cdot \text{delta}_A + w_B \cdot \text{delta}_B\bigr)$$

This gives:
- Photorealistic Cycles glass refraction, plasma glow, and inter-wire scatter at real-time GPU frame rates in DaVinci Resolve.
- Smooth arbitrary transitions between *any* pair of digits (or partial warmup/flicker brightness) with only 11 digit plates.
- True HDR dynamic range for linear bloom and color-managed output (`Rec.709`, `sRGB`, `DaVinci Wide Gamut`, `ACEScg`/`ACEScct`).

---

## Re-Rendering Plates

If you adjust studio lighting, glass roughness, or filament brightness in `blender/in8_nixie_tube.blend` or `blender/ne2_neon_separators.blend`:

1. Render the unlit state (`base_off.exr` / `colon_off.exr` / `decimal_off.exr`) and each lit state at `1440×2160`, OpenEXR 16-bit half-float ZIP, Linear Rec.709 RGBA with transparent film.
2. Compute each `delta_*.exr` as `max(0, lit - off)` in linear space (keeping alpha from the lit/off render).
3. Save the updated `.exr` files into `assets/nixie/` and rebuild `openfx/nixie/` — CMake automatically invokes `tools/pack_assets.py` to re-crop and re-bundle the updated plates into `NixieTube.ofx.bundle`.
