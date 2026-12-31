# Nixie Tube OpenFX User Guide

The Nixie Tube OpenFX suite (`NixieTube.ofx.bundle`) renders photorealistic IN-8 Nixie tube counters, clocks, stopwatches, and Gregorian calendar dates in DaVinci Resolve on macOS (Apple Silicon `arm64`), accelerated via Metal with a multi-threaded CPU fallback.

Every pixel is synthesized in linear HDR from pre-rendered 16-bit half-float EXR plates (`base_off` + additive `delta_0..9` + camera-matched NE-2 neon `colon` and `decimal` separator plates) bundled directly inside the plugin.

---

## Included Plugins & Contexts

A single self-contained `NixieTube.ofx.bundle` registers **three plugins**, each available in two Resolve contexts:

- **Generators** (`Edit › Effects › Toolbox › Generators`): Drag directly onto an empty video track above footage with transparent RGBA alpha (**Nixie Tube**, **Nixie Clock**, **Nixie Date**).
- **Filters** (`Edit / Color / Fusion › Open FX › Filters › Nixie`): Apply to a clip, Adjustment Clip, or Fusion node with premultiplied-alpha glass compositing (or uncheck **Composite Over Input** for tubes-only alpha output).

### 1. Nixie Tube (Counter / Manual / Per-Digit)

- **Digit Count**: `1`–`12` tubes with optional **Leading Zeros** in numeric modes.
- **Manual**: Keyframeable integer **Value** with optional **Step at Keyframes** (holds each beat flat until the next keyframe) or smooth interpolation.
- **Counter**: Automatic up/down counter via **Start Value**, signed keyframeable **Rate (per sec)**, **Start Frame**, and optional **Stop Value** clamp.
- **Per-Digit**: Individual `Off` / `0`–`9` control for each active tube.

### 2. Nixie Clock (Time / Stopwatch / Countdown)

- **Direct Unit Keyframing**: Keyframe **Hours**, **Minutes**, **Seconds**, and **Milliseconds** directly at timeline beats. Linear interpolation rolls cleanly over base-60 boundaries forward (`12:59:58 → 13:00:02`) and backward (`00:01:02 → 00:00:58`), or enable **Step at Keyframes** for instant beat jumps.
- **Live Auto-Tick**: Keyframeable **Auto-Tick Rate** (`0.0` = keyframed only, `1.0` = real-time clock, `-1.0` = real-time countdown) relative to **Tick Start Frame**.
- **Display Format**: Independent **Show Hours**, **Show Minutes**, **Show Seconds** toggles; **Fractional Seconds Digits** (`0`–`3` using the NE-2 decimal bulb); **Hours Mode** (`24-Hour (00-23)`, `12-Hour (01-12)`, `Stopwatch (00-99)`); **Leading Zeros** (leftmost visible unit only); and **Colon Mode** (`Steady On`, `Blink 1 Hz`, `Pulse 1 Hz`, `Off`).

### 3. Nixie Date (Gregorian Calendar)

- **Direct Unit Keyframing**: Keyframe **Year**, **Month**, and **Day** directly. Continuous proleptic Gregorian interpolation accurately handles 28/29/30/31-day months, leap years (including 100/400 century rules), and December ↔ January year transitions in both directions, or enable **Step at Keyframes** for instant jumps.
- **Display Format**: Independent **Show Year**, **Show Month**, **Show Day** toggles; **Date Order** (`Y-M-D`, `M-D-Y`, `D-M-Y`); **Year Format** (`4-Digit (YYYY)`, `2-Digit (YY)`); **Separator Style** (`Decimal Dot (.)`, `Colon (:)`, `Space`); and **Leading Zeros**.

---

## Shared Features

### Stateless Cross-Fade Animation

All digit transitions are deterministic and 100% scrub-safe / thread-safe:

- **Fade Duration** configurable in **Frames** or **Seconds**.
- **Fade Curve**: `Linear`, `Smoothstep`, or `Physical Nixie` (fast neon gas ignition, smooth afterglow decay).
- **Fade Alignment**: `Finish at Change` (default), `Centered`, or `Start at Change`.
- **Display Power**: Keyframeable master display power (`0` = off, `1` = on).

### Power & Flicker Sequences

Under the collapsible **Power & Flicker** group on all three plugins:

- **Warmup Duration** (`Off → On`) — Cold-cathode strike-up sequence triggered when keyframing **Display Power** upward.
- **Cooldown Duration** (`On → Off`) — Exponential capacitor-discharge glow decay when powering down.
- **Tube Stagger** — `Random Breakdown`, `Left to Right`, or `Right to Left` staggered ignition across tubes.
- **Ignition Sputter** — Warmup-only ionization stutter with brief overshoot.
- **Steady Flicker / Flicker Speed** — Deterministic band-limited analog AC ripple / plasma shimmer.
- **Aging Grit** — Sparse cathode micro-dips simulating vintage tube wear.
- **Flicker Seed** — Changes the deterministic per-tube noise pattern.

### Output Color Spaces

- **Display-referred** (AgX-inspired soft highlight roll-off so glowing filaments keep rich orange/gold saturation): `Rec.709 (Gamma 2.4)`, `sRGB`.
- **Scene-referred** (full linear HDR pass-through with exact 3×3 gamut conversion): `Linear Rec.709`, `DaVinci Wide Gamut / Intermediate`, `ACEScg`, `ACEScct`.

### Look & Layout

- **Scale**, **Position**, **Tube Spacing**, and **Separator Spacing** (Clock & Date).
- **Filament Brightness**, **Tube Ambient**, and quarter-resolution linear HDR **Glow / Bloom**.
- **Custom Assets Directory** (optional) — Override the bundled EXR plates with a custom folder of `base_off.exr` + `delta_0..9.exr` (and optional `colon_*` / `decimal_*` plates).

### Built-In Metal Instrument Frame

Matching the sibling Retro Rotary suite, all three Nixie plugins include an auto-fitting 1950s/60s cast-metal bezel rendered directly inside the plugin:

- **Show Metal Frame** (uncheck for bare glass tubes)
- **Window Height** (`0.2`–`3.0`), **Window Width Trim**, **Frame Y Offset** (ideal for cropping out the glass tube base/pins while keeping the cathode mesh framed cleanly)
- **Frame Scale**, **Corner Radius**, **Show Corner Screws**, **Show Index Pointers**
- **Metal Color**, **Bezel Opacity**, **Crinkle Texture**, **Bevel Highlight / Shadow**
- **Backing Cavity Opacity**, **Inner Rim Shadow**, **Outer Drop Shadow**
- **Manual Proportion Overrides**: **Side Flange Width**, **Top / Bottom Flange**, **Bevel Width**, **Screw Size**, **Pointer Size**

Neon HDR bloom softly spills over the recessed dark cavity and inner bezel rim, and every numeric parameter is keyframeable.
