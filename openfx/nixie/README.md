# Nixie Tube OpenFX Plugin Suite

Native macOS (Apple Silicon `arm64`) Metal-accelerated OpenFX 1.4 plugin suite for DaVinci Resolve, exporting **Nixie Tube**, **Nixie Clock**, and **Nixie Date** in both **Generator** and **Filter** contexts.

- **Full user guide & controls:** [docs/nixie-plugin.md](../../docs/nixie-plugin.md)
- **Build, test & architecture guide:** [docs/nixie-development.md](../../docs/nixie-development.md)
- **Blender & EXR asset pipeline:** [docs/blender-assets.md](../../docs/blender-assets.md)

## Quick Build, Test & Install

```bash
cmake -B build
cmake --build build -j
ctest --test-dir build --output-on-failure
./tools/install.sh
```
