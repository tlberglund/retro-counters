# Retro Counters

This repo contains two retro numeric display suites for **DaVinci Resolve**,— plus the Blender 3D models, vector references, and linear HDR EXR plates that power them.

### Retro Rotary Suite (`fusion/rotary/`)
Fusion-native 3D Edit-page generators modeled after 1950s/60s mechanical drum counters, with ease-in/ease-out detent carry, optional motion blur, and a built-in auto-fitting cast-metal bezel.

<img width="592" height="270" alt="counter-animation" src="https://github.com/user-attachments/assets/3492df5d-26ec-4fbd-bcb7-36a0ca048a40" />

### Nixie Tube OpenFX Suite (`openfx/nixie/`)
Native Apple Silicon (`arm64`) Metal-accelerated OpenFX 1.4 plugins rendering photorealistic IN-8 Nixie tubes and NE-2 neon separators from additive 16-bit linear HDR EXR plates, with physical cross-fades, power-up/flicker simulation, color-managed output, and a matching built-in cast-metal bezel. This is an OpenFX plugin, and it would be nice if I'd tested a Windows build or deploying it into some other OpenFX-compatible editor, but alas, I am a man of clay feet.

<img width="584" height="240" alt="nixie-animation" src="https://github.com/user-attachments/assets/3c041c96-8e14-42d0-8da3-2ad288946a28" />


---

## Included Displays

| Display | Retro Rotary (Fusion Generators) | Nixie Tube (OpenFX Generators & Filters) |
| --- | --- | --- |
| **Counter / Currency** | **Retro Rotary Counter** — 1–8 digits, decimals, `$`/`€`/`£`/`¥`/`+`/`-` prefix (which tbh don't look all that great yet), thousands separators, odometer carry | **Nixie Tube** — 1–12 tubes, Manual / Auto Counter / Per-Digit modes, step or cross-fade transitions |
| **Clock / Stopwatch** | **Retro Rotary Clock** — Directly keyframeable H/M/S/ms, 12-stop `0–5` tens wheels, 24h/12h/stopwatch, 3D colons & fractional seconds | **Nixie Clock** — Directly keyframeable H/M/S/ms + live Auto-Tick, NE-2 colons & fractional seconds (`0`–`3` digits) |
| **Calendar Date** | **Retro Rotary Date** — Directly keyframeable Y/M/D, leap-year Gregorian rollover, 5 formats including wide `JAN–DEC` month drum | **Nixie Date** — Directly keyframeable Y/M/D, leap-year Gregorian rollover, `Y-M-D` / `M-D-Y` / `D-M-Y`, 4- or 2-digit year (no JAN-DEC because nixie tubes are strictly numeric, and we value realism here, I guess?) |
| **Built-In Bezel** | Auto-fitting 1950s/60s cast-metal frame with circular slotted screws, red index pointers & shadows (moves when you drag the generator around the frame) | Matching auto-fitting cast-metal frame with neon bloom spillover over the recessed cavity & rim (also stays locked to the display) |

---

## Quick Start

MacOS only here, because I wouldn't want to give you a comprehensive product, now would I? Just something that was convenient for me.

### Install the Retro Rotary Generators (Fusion)

```bash
./fusion/rotary/install.sh
```

Then in DaVinci Resolve on the **Edit** page, open **Effects › Toolbox › Generators › Fusion Generators** (or search `Retro`) and drag **Retro Rotary Counter**, **Retro Rotary Clock**, or **Retro Rotary Date** onto any video track.

### Build & Install the Nixie Tube OpenFX Suite

Requires macOS on Apple Silicon (`arm64`), Xcode Command Line Tools, CMake 3.20+, Python 3, and the DaVinci Resolve OpenFX Developer SDK (installed automatically with DaVinci Resolve).

```bash
cd openfx/nixie
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
./tools/install.sh
```

Restart DaVinci Resolve. All three plugins (**Nixie Tube**, **Nixie Clock**, **Nixie Date**) appear under both **Edit › Effects › Toolbox › Generators** and **Open FX › Filters › Nixie**.

---

## Repository Structure

```text
digits/
├── fusion/rotary/          # Fusion Edit-page .setting generators & install script
├── openfx/nixie/           # C++/Objective-C++/Metal OpenFX 1.4 plugin suite & tests
├── blender/                # Blender source scenes
├── assets/nixie/           # Pre-rendered 4K 16-bit half-float linear Rec.709 EXR plates
└── docs/                   # Detailed user guides, build docs, and asset pipeline notes
```

---

## Documentation

- **[Retro Rotary Generators Guide](docs/rotary-generators.md)** — Installation, full control tables for Counter / Clock / Date, rollover keyframing, built-in Metal Instrument Frame, and Motion Blur tips.
- **[Nixie Tube OpenFX User Guide](docs/nixie-plugin.md)** — Generator vs. Filter usage, Counter / Clock / Date modes, animation curves, Power & Flicker sequences, output color spaces, and Metal Instrument Frame.
- **[Nixie OpenFX Development & Build Guide](docs/nixie-development.md)** — Architecture, CMake options, unit & Metal-parity tests, asset packing, and packaging/install details.
- **[Blender & EXR Asset Pipeline](docs/blender-assets.md)** — How the IN-8 Nixie, NE-2 neon, and Cold-War rotary scenes are built, how additive linear EXR delta plates work, and how to re-render them.

---

## License

Released under the [MIT License](LICENSE).
