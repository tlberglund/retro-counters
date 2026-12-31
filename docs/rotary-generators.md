# Retro Rotary Generators Guide

The Retro Rotary suite consists of three self-contained DaVinci Resolve Fusion `.setting` macros in [`fusion/rotary/`](../fusion/rotary/) modeled after 1950s/60s Cold-War mechanical drum indicators:

- **`Retro Rotary Counter.setting`** — 1–8 digit integer, decimal, and currency counter.
- **`Retro Rotary Clock.setting`** — Mechanical clock, stopwatch, and countdown timer with true 12-stop `0–5` tens wheels.
- **`Retro Rotary Date.setting`** — Leap-year-accurate Gregorian calendar display with numeric or wide `JAN–DEC` month wheel.

All three render with transparent RGBA backgrounds, include an auto-fitting cast-metal instrument bezel rendered *inside* the generator (so it moves and scales cleanly with Edit **Video › Transform**), and require no external plugins or image files.

---

## Installation (macOS)

### Edit Page Generators (Recommended)

Run the install script from the repository root:

```bash
./fusion/rotary/install.sh
```

Or copy the `.setting` files manually:

```bash
DEST="$HOME/Library/Application Support/Blackmagic Design/DaVinci Resolve/Fusion/Templates/Edit/Generators"
mkdir -p "$DEST"
cp "fusion/rotary/Retro Rotary Counter.setting" \
   "fusion/rotary/Retro Rotary Clock.setting" \
   "fusion/rotary/Retro Rotary Date.setting" \
   "$DEST/"
```

In DaVinci Resolve:
1. Open the **Edit** page.
2. Go to **Effects › Toolbox › Generators › Fusion Generators** (or search `Retro`).
3. Drag **Retro Rotary Counter**, **Retro Rotary Clock**, or **Retro Rotary Date** onto a video track above your footage.

### Fusion Page (Optional)

- Drag any `.setting` file directly from Finder into the Fusion node graph, or find installed templates under **Effects › Templates › Edit › Generators**.
- To make them searchable via `Shift+Space` in Fusion, copy them into `~/Library/Application Support/Blackmagic Design/DaVinci Resolve/Fusion/Macros/`.
- Every generator is a `GroupOperator` macro — double-click the node in Fusion to inspect or modify the internal 3D scene, lighting, or bezel nodes.

---

## Generator Controls

### Retro Rotary Counter (Numbers & Currency)

| Control | Description |
| --- | --- |
| **Number of Digits** | `1`–`8` (default `4`). Visible drums and the metal bezel auto-center and auto-fit. |
| **Decimal Places** | `0`–`4` slider (up to `7` typed). Places a fixed 3D decimal dot and scales **Counter Value** naturally (e.g., `19.62` with `2` decimal places displays `19.62`). |
| **Prefix Symbol** | `None`, `$`, `€`, `£`, `¥`, `+`, or `-` placed to the left of the leftmost drum (auto-centered). |
| **Thousands Separator** | `None`, `Comma (,)`, `Dot (.)`, or `Space` inserted automatically every 3 integer digits. |
| **Counter Value** | Keyframe forward or backward to any integer or decimal value. |
| **Mechanical Ease** | Detent ease-in/ease-out dwell (`0` = linear spin, `0.85` = authentic mechanical snap). |
| **Odometer Carry** | When enabled, higher digits stay stationary until the lower digit sweeps `9 → 0` (or `0 → 9` in reverse). |
| **Digit Spacing / Separator Gap / Decimal & Comma Size / Decimal Vertical Offset / Prefix Gap / Prefix Size** | Fine-tunes spacing, symbol sizing, and vertical alignment. |

### Retro Rotary Clock (Time / Stopwatch / Countdown)

| Control | Description |
| --- | --- |
| **Hours / Minutes / Seconds / Milliseconds** | Directly keyframeable continuous values. Keyframing between any two times automatically interpolates total elapsed time so the smallest visible unit counts continuously, rolls over base-60 boundaries (`59 → 00` forward, `00 → 59` backward), and carries cleanly into the next unit. |
| **Show Hours / Show Minutes / Show Seconds** | Independent toggles for any unit combination (`HH`, `MM`, `SS`, `HH:MM`, `MM:SS`, `HH:MM:SS`, etc.); colons and bezel width adapt automatically. |
| **Fractional Seconds Digits** | `0`–`3` (off, tenths `.d`, hundredths `.dd`, or thousandths `.ddd`). |
| **Hours Mode** | `24-Hour (00-23)`, `12-Hour (01-12)`, or `Stopwatch (00-99)`. |
| **Colon / Decimal Size / Colon Dot Spread / Decimal Vertical Offset** | Tunes 3D colon and decimal separator sizing and alignment. |

> **Note on tens wheels:** The tens-of-minutes and tens-of-seconds drums use true 12-stop `0–5` cylinders (`0 1 2 3 4 5 0 1 2 3 4 5`), so rolling `59 → 00` rotates forward cleanly instead of snapping backward.

### Retro Rotary Date (Calendar Dates)

| Control | Description |
| --- | --- |
| **Year / Month / Day** | Directly keyframeable calendar values. Keyframing between any two dates steps through every calendar day first, honoring 28/29/30/31-day months and leap years (including century rules), and carries December ↔ January into the year in either direction. |
| **Show Year / Show Month / Show Day** | Independent toggles (`YYYY-MM-DD`, `MMM YYYY`, `DD MMM`, `YYYY`, etc.); separators and bezel width adapt automatically. |
| **Date Format** | `YYYY-MM-DD`, `MM-DD-YYYY`, `DD-MM-YYYY`, `DD MMM YYYY`, or `MMM DD YYYY` (`MMM` formats use a dedicated wide 12-stop `JAN–DEC` cylinder). |
| **Separator Style** | `Dash (-)`, `Slash (/)`, `Dot (.)`, or `None (Space)`. |
| **Month Roller Width / Separator Gap / Separator Size / Dot Vertical Offset** | Adjusts the wide `MMM` drum width and separator styling. |

---

## Shared Controls (All Three Generators)

### Drum Geometry, Typography & Lighting

- **Roller Width / Camera Distance / Zero Alignment (Deg)** — Drum width, framing distance, and zero-stop angular calibration.
- **Font / Style / Digit Size / Digit Pitch / Digit Color / Drum Color / Surface Grain** — Defaults to **DIN Alternate Bold**, aged ivory on matte charcoal enamel with subtle grain.
- **Drum Sheen / Sheen Tightness / Key Light / Ambient Fill** — 3D cylindrical specular highlight and directional shading.

### Motion Blur

- **Motion Blur / Motion Blur Quality / Shutter Angle** — Optional 3D sub-frame rotational motion blur (`Quality = 4`, `180°` shutter by default). For smooth real-time Edit playback with Motion Blur enabled, turn on **Playback › Render Cache › Smart**.

### Built-In Metal Instrument Frame

Rendered inside each generator *before* Edit **Video › Transform**, so moving, zooming, or rotating the clip on the Edit page keeps the frame locked to the drums automatically. The bezel uses a 32-bit float heightfield → normal map (`CreateBumpMap`) → procedural HDR studio softbox PBR `Shader` pipeline with tactile wrinkle-enamel normal perturbation, bare-metal ridge wear, recessed countersinks, and 3D domed slotted corner screws:

| Control | Description |
| --- | --- |
| **Show Metal Frame** | On by default; uncheck to bypass the frame and output bare 3D drums. |
| **Window Height** | `1.0` frames one crisp active digit row; drag higher to reveal neighboring digits peeking above/below. |
| **Window Width Trim** | Adds or trims left/right margin around the auto-fitted drums. |
| **Frame Scale / Corner Radius** | Scales flanges, bevel, circular corner screws, index pointers, drop shadow, and crinkle grain proportionally to the window, plus die-cast corner rounding. |
| **Show Corner Screws / Show Index Pointers** | Toggles the four 3D domed slotted steel machine screws (always anchored in the outer bezel corners regardless of flange dimensions) and red side alignment triangles. |
| **Metal Color / Bezel Opacity / Crinkle Texture / Bevel Highlight / Bevel Shadow** | Cast gunmetal color, adjustable bezel opacity (`1.0` = guaranteed 100% opaque by default), normal-perturbing cast-iron wrinkle enamel, studio softbox reflection/highlight strength, and directional shadow contrast. |
| **Edge Wear / Glass Glare** | Organic bare-metal rub-off along convex chamfer ridges and optional subtle recessed glass reflection over the counter aperture (`0` = off). |
| **Backing Cavity Opacity / Inner Rim Shadow / Outer Drop Shadow** | Recessed interior darkness, rim overhang shadow onto the drums, and cast shadow over footage. |
| **Top / Bottom / Left / Right Flange / Bevel Width / Screw Size / Screw Offset / Pointer Size** | Independent four-side flange controls (expand top or bottom for a nameplate while corner screws remain corner-anchored) plus bevel, screw diameter, corner-to-screw inset distance, and pointer size overrides. |

### Frame Label

Optional customizable nameplate lettering shaded directly into the bezel's 2.5D heightfield and material passes (empty by default):

| Control | Description |
| --- | --- |
| **Label Text / Font / Style** | Any custom instrument title (e.g., `TOTAL CYCLES`, `ELAPSED TIME`, `LAUNCH DATE`) with full system font and style selection. |
| **Label Size / Label Tracking** | Proportional label sizing (scales with **Frame Scale** and **Camera Distance**) and character spacing. |
| **Label Position** | Anchors `(0, 0)` automatically to the center of the **Top Flange**, **Bottom Flange**, **Left Flange**, **Right Flange**, or **Free (Center)** so labels stay centered as you resize flanges. |
| **Label X Offset / Label Y Offset** | Fine-tunes placement from the chosen flange anchor, locked proportionally to the bezel. |
| **Label Appearance** | **Engraved (Stamped)** recessed metal, **Engraved (Paint-Filled)** recessed groove with paint infill, **Embossed (Raised)** cast metal letters, or **Painted (Thick Enamel)** silkscreened paint with subtle physical film thickness and satin sheen. |
| **Label Relief / Thickness / Label Color** | Controls stamping depth, embossed height, or paint thickness, plus aged-ivory (or any custom) paint color. |
