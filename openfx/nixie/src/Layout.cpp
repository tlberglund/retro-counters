#include "Layout.h"

#include <algorithm>

namespace nixie {

DisplayLayout computeDisplayLayout(const LayoutParams& params) {
    DisplayLayout layout;

    const bool heterogeneous = params.slotCount > 0;
    const int n = heterogeneous
                      ? std::max(1, std::min(kMaxSlots, params.slotCount))
                      : std::max(1, std::min(kMaxDigits, params.digitCount));
    layout.digitCount = n;

    const float digitAspect = (params.assetHeight > 0)
                                  ? static_cast<float>(params.assetWidth) / static_cast<float>(params.assetHeight)
                                  : 0.32f;
    const float sepAspect = (params.sepHeight > 0 && params.sepWidth > 0)
                                ? static_cast<float>(params.sepWidth) / static_cast<float>(params.sepHeight)
                                : (digitAspect * 0.28f);

    const float clampedScale = std::max(0.01f, params.scale);
    layout.tubeHeightPx = clampedScale * static_cast<float>(params.frameHeight);
    layout.tubeWidthPx = layout.tubeHeightPx * digitAspect;
    layout.sepWidthPx = layout.tubeHeightPx * sepAspect;
    layout.gapPx = params.spacing * layout.tubeWidthPx;
    layout.sepGapPx = params.separatorSpacing * layout.tubeWidthPx;

    auto slotWidth = [&](SlotKind k) -> float {
        return (k == SlotKind::DigitTube) ? layout.tubeWidthPx : layout.sepWidthPx;
    };

    float totalWidth = 0.0f;
    for (int i = 0; i < n; ++i) {
        const SlotKind kind = heterogeneous ? params.slotKinds[i] : SlotKind::DigitTube;
        layout.slotKinds[i] = kind;
        totalWidth += slotWidth(kind);
        if (i + 1 < n) {
            const SlotKind nextKind = heterogeneous ? params.slotKinds[i + 1] : SlotKind::DigitTube;
            const bool touchesSep = (kind != SlotKind::DigitTube) || (nextKind != SlotKind::DigitTube);
            totalWidth += touchesSep ? layout.sepGapPx : layout.gapPx;
        }
    }

    const float anchorX = params.posX * static_cast<float>(params.frameWidth);
    const float anchorY = params.posY * static_cast<float>(params.frameHeight);

    float curX = anchorX - 0.5f * totalWidth;
    const float y0 = anchorY - 0.5f * layout.tubeHeightPx;
    const float y1 = y0 + layout.tubeHeightPx;

    for (int i = 0; i < n; ++i) {
        const SlotKind kind = layout.slotKinds[i];
        const float w = slotWidth(kind);
        layout.rects[i] = {curX, y0, curX + w, y1};
        curX += w;
        if (i + 1 < n) {
            const SlotKind nextKind = layout.slotKinds[i + 1];
            const bool touchesSep = (kind != SlotKind::DigitTube) || (nextKind != SlotKind::DigitTube);
            curX += touchesSep ? layout.sepGapPx : layout.gapPx;
        }
    }

    return layout;
}

} // namespace nixie
