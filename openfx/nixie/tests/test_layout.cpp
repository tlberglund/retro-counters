#include "Layout.h"

#include <cmath>
#include <iostream>

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (!(cond)) {                                                                      \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond << "\n";   \
            return 1;                                                                       \
        }                                                                                   \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                               \
    do {                                                                                    \
        if (std::abs((a) - (b)) > (eps)) {                                                  \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " << (a)            \
                      << " != " << (b) << " (eps=" << (eps) << ")\n";                       \
            return 1;                                                                       \
        }                                                                                   \
    } while (0)

using namespace nixie;

int main() {
    LayoutParams p;
    p.frameWidth = 1920;
    p.frameHeight = 1080;
    p.assetWidth = 654;
    p.assetHeight = 2035;
    p.digitCount = 4;
    p.scale = 0.5f;
    p.posX = 0.5f;
    p.posY = 0.5f;
    p.spacing = 0.1f;

    auto layout = computeDisplayLayout(p);
    CHECK(layout.digitCount == 4);
    CHECK_NEAR(layout.tubeHeightPx, 540.0f, 1e-3f);
    CHECK_NEAR(layout.tubeWidthPx / layout.tubeHeightPx, 654.0f / 2035.0f, 1e-5f);
    CHECK_NEAR(layout.gapPx, 0.1f * layout.tubeWidthPx, 1e-3f);

    // Centered horizontally and vertically around (960, 540)
    const float leftEdge = layout.rects[0].x0;
    const float rightEdge = layout.rects[3].x1;
    CHECK_NEAR(0.5f * (leftEdge + rightEdge), 960.0f, 1e-3f);
    CHECK_NEAR(0.5f * (layout.rects[0].y0 + layout.rects[0].y1), 540.0f, 1e-3f);

    // Uniform gaps between adjacent tubes
    for (int i = 0; i < 3; ++i) {
        CHECK_NEAR(layout.rects[i + 1].x0 - layout.rects[i].x1, layout.gapPx, 1e-3f);
    }

    // Top-down EXR to bottom-up OFX Y-flip mapping
    float u = 0.0f, v = 0.0f;
    // Top of tube in OFX (y1) -> EXR v = 0.0
    pixelToAssetUV(layout.rects[0].x0, layout.rects[0].y1, layout.rects[0], u, v);
    CHECK_NEAR(u, 0.0f, 1e-5f);
    CHECK_NEAR(v, 0.0f, 1e-5f);
    // Bottom of tube in OFX (y0) -> EXR v = 1.0
    pixelToAssetUV(layout.rects[0].x1, layout.rects[0].y0, layout.rects[0], u, v);
    CHECK_NEAR(u, 1.0f, 1e-5f);
    CHECK_NEAR(v, 1.0f, 1e-5f);

    // Heterogeneous Clock row: HH:MM.d (5 digits + 1 colon + 1 decimal = 7 slots)
    {
        LayoutParams hp = p;
        hp.sepWidth = 180;
        hp.sepHeight = 2035;
        hp.spacing = 0.05f;
        hp.separatorSpacing = 0.12f;
        hp.slotCount = 7;
        hp.slotKinds = {
            SlotKind::DigitTube, SlotKind::DigitTube,
            SlotKind::ColonBulb,
            SlotKind::DigitTube, SlotKind::DigitTube,
            SlotKind::DecimalBulb,
            SlotKind::DigitTube,
        };
        auto hl = computeDisplayLayout(hp);
        CHECK(hl.digitCount == 7);
        CHECK_NEAR(hl.sepWidthPx / hl.tubeHeightPx, 180.0f / 2035.0f, 1e-5f);
        // Auto-centered around 960
        CHECK_NEAR(0.5f * (hl.rects[0].x0 + hl.rects[6].x1), 960.0f, 1e-3f);
        // Digit-to-digit gap uses spacing; digit-to-separator gap uses separatorSpacing
        CHECK_NEAR(hl.rects[1].x0 - hl.rects[0].x1, hl.gapPx, 1e-3f);
        CHECK_NEAR(hl.rects[2].x0 - hl.rects[1].x1, hl.sepGapPx, 1e-3f);
        CHECK_NEAR(hl.rects[3].x0 - hl.rects[2].x1, hl.sepGapPx, 1e-3f);
        // Separator vertical bounds match digit tubes identically
        CHECK_NEAR(hl.rects[2].y0, hl.rects[0].y0, 1e-5f);
        CHECK_NEAR(hl.rects[2].y1, hl.rects[0].y1, 1e-5f);
    }

    std::cout << "test_layout PASSED\n";
    return 0;
}
