#pragma once

#include "DigitAnimator.h"

#include <array>

namespace nixie {

struct LayoutParams {
    int frameWidth = 1920;
    int frameHeight = 1080;
    int assetWidth = 654;
    int assetHeight = 2035;
    int sepWidth = 180;
    int sepHeight = 2035;
    int digitCount = 4;               // Used when slotCount == 0 (homogeneous DigitTube row)
    int slotCount = 0;                // When > 0, lays out heterogeneous slotKinds[0..slotCount-1]
    std::array<SlotKind, kMaxSlots> slotKinds{};
    float scale = 0.5f;               // Tube height as a fraction of frameHeight
    float posX = 0.5f;                // Normalized anchor X in [0..1] (0 = left, 1 = right)
    float posY = 0.5f;                // Normalized anchor Y in [0..1] (0 = bottom, 1 = top, OFX coords)
    float spacing = 0.05f;            // Gap between adjacent DigitTubes as fraction of rendered tube width
    float separatorSpacing = 0.05f;   // Gap adjacent to separator slots as fraction of rendered tube width

    LayoutParams() {
        slotKinds.fill(SlotKind::DigitTube);
    }
};

// Axis-aligned rectangle in OpenFX pixel coordinates (origin at bottom-left, y increases upward).
struct TubeRect {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

struct DisplayLayout {
    int digitCount = 0; // Active slot count (1..kMaxSlots)
    float tubeWidthPx = 0.0f;
    float tubeHeightPx = 0.0f;
    float sepWidthPx = 0.0f;
    float gapPx = 0.0f;
    float sepGapPx = 0.0f;
    std::array<SlotKind, kMaxSlots> slotKinds{};
    std::array<TubeRect, kMaxSlots> rects{};

    DisplayLayout() {
        slotKinds.fill(SlotKind::DigitTube);
    }
};

DisplayLayout computeDisplayLayout(const LayoutParams& params);

// Maps an OpenFX pixel center (px + 0.5, py + 0.5) inside `rect` to top-down EXR texture UV in [0..1].
// Top of tube (OFX y1) maps to EXR v = 0.0; bottom of tube (OFX y0) maps to EXR v = 1.0.
inline void pixelToAssetUV(float pxCenter, float pyCenter, const TubeRect& rect, float& uOut, float& vOut) {
    const float w = rect.x1 - rect.x0;
    const float h = rect.y1 - rect.y0;
    uOut = (w > 0.0f) ? (pxCenter - rect.x0) / w : 0.0f;
    // Flip Y: OFX y increases upward, EXR v increases downward
    vOut = (h > 0.0f) ? 1.0f - ((pyCenter - rect.y0) / h) : 0.0f;
}

} // namespace nixie
