#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nixie {

enum class LabelAnchor : int {
    TopFlange    = 0,
    BottomFlange = 1,
    LeftFlange   = 2,
    RightFlange  = 3,
    FreeCenter   = 4,
};

enum class LabelAppearance : int {
    EngravedStamped    = 0,
    EngravedPaintFill  = 1,
    EmbossedRaised     = 2,
    PaintedThickEnamel = 3,
};

// Curated macOS instrument font presets (indices match OFX ChoiceParam options).
// Index 13 is "Custom..." which resolves customFontName via CoreText.
constexpr int kNumLabelFontPresets = 14;
constexpr int kLabelFontPresetCustom = 13;

const char* labelFontPresetDisplayName(int presetIndex);
const char* labelFontPresetPostScriptName(int presetIndex);

// Cached rasterized glyph bitmap in OpenFX bottom-up pixel coordinates.
// Each pixel stores 2 floats (RG32Float):
//   rgData[(y * width + x) * 2 + 0] = crisp anti-aliased glyph coverage [0..1]
//   rgData[(y * width + x) * 2 + 1] = micro-beveled smooth height profile [0..1]
struct LabelRaster {
    int width = 0;
    int height = 0;
    float centerX = 0.0f; // Visual ink center X inside bitmap [0..width]
    float centerY = 0.0f; // Visual ink center Y inside bitmap [0..height] (bottom-up)
    uint64_t cacheId = 0; // Monotonic ID for O(1) Metal texture cache lookup
    std::vector<float> rgData;

    bool valid() const {
        return width > 0 && height > 0 &&
               rgData.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 2;
    }
};

// Thread-safe cached CoreText label rasterizer.
// Returns nullptr if text is empty or whitespace-only.
std::shared_ptr<const LabelRaster> rasterizeFrameLabel(const std::string& text,
                                                       int fontPreset,
                                                       const std::string& customFontName,
                                                       float fontSizePx,
                                                       float tracking,
                                                       LabelAppearance appearance,
                                                       float scaleRefPx);

} // namespace nixie
