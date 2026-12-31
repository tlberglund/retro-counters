#include "AssetLoader.h"
#include "CpuRenderer.h"

#include <cmath>
#include <iostream>
#include <vector>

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

// Build a synthetic 16x32 asset set so CPU renderer tests run in milliseconds with exact ground truth.
static TubeAssetSet makeSyntheticAssets() {
    TubeAssetSet set;
    set.width = 16;
    set.height = 32;
    set.sourceDir = "synthetic";
    set.cacheKey = "synthetic:16x32";
    const size_t n = static_cast<size_t>(set.width * set.height * 4);
    for (int i = 0; i < kNumAssetLayers; ++i) {
        set.layersHalf[i].assign(n, floatToHalf(0.0f));
    }

    for (int y = 0; y < set.height; ++y) {
        for (int x = 0; x < set.width; ++x) {
            const size_t idx = (static_cast<size_t>(y * set.width + x)) * 4;
            // Base glass region: x in [2..13], y in [2..29]
            const bool inside = (x >= 2 && x <= 13 && y >= 2 && y <= 29);
            if (inside) {
                // Semi-transparent glass (A = 0.5)
                set.layersHalf[0][idx + 0] = floatToHalf(0.10f);
                set.layersHalf[0][idx + 1] = floatToHalf(0.08f);
                set.layersHalf[0][idx + 2] = floatToHalf(0.06f);
                set.layersHalf[0][idx + 3] = floatToHalf(0.50f);
            }
            // Bright filament core inside [5..10, 10..21] for each delta_d with distinct R intensity
            const bool core = (x >= 5 && x <= 10 && y >= 10 && y <= 21);
            if (core) {
                for (int d = 0; d < 10; ++d) {
                    set.layersHalf[1 + d][idx + 0] = floatToHalf(10.0f + static_cast<float>(d));
                    set.layersHalf[1 + d][idx + 1] = floatToHalf(2.5f);
                    set.layersHalf[1 + d][idx + 2] = floatToHalf(0.1f);
                    set.layersHalf[1 + d][idx + 3] = floatToHalf(0.50f);
                }
            }
        }
    }
    // Build synthetic separator layers (8x32)
    set.sepWidth = 8;
    set.sepHeight = 32;
    set.hasSeparators = true;
    const size_t sepN = static_cast<size_t>(set.sepWidth * set.sepHeight * 4);
    for (int i = 0; i < kNumSepLayers; ++i) {
        set.sepLayersHalf[i].assign(sepN, floatToHalf(0.0f));
    }
    for (int y = 4; y <= 27; ++y) {
        for (int x = 1; x <= 6; ++x) {
            const size_t idx = (static_cast<size_t>(y * set.sepWidth + x)) * 4;
            // colon_off (0) and decimal_off (2)
            set.sepLayersHalf[0][idx + 0] = floatToHalf(0.15f);
            set.sepLayersHalf[0][idx + 1] = floatToHalf(0.12f);
            set.sepLayersHalf[0][idx + 2] = floatToHalf(0.10f);
            set.sepLayersHalf[0][idx + 3] = floatToHalf(0.60f);
            set.sepLayersHalf[2][idx + 0] = floatToHalf(0.12f);
            set.sepLayersHalf[2][idx + 1] = floatToHalf(0.10f);
            set.sepLayersHalf[2][idx + 2] = floatToHalf(0.08f);
            set.sepLayersHalf[2][idx + 3] = floatToHalf(0.55f);
            // colon_delta (1) and decimal_delta (3)
            set.sepLayersHalf[1][idx + 0] = floatToHalf(30.0f);
            set.sepLayersHalf[1][idx + 1] = floatToHalf(5.0f);
            set.sepLayersHalf[1][idx + 2] = floatToHalf(0.2f);
            set.sepLayersHalf[1][idx + 3] = floatToHalf(0.60f);
            set.sepLayersHalf[3][idx + 0] = floatToHalf(24.0f);
            set.sepLayersHalf[3][idx + 1] = floatToHalf(4.0f);
            set.sepLayersHalf[3][idx + 2] = floatToHalf(0.2f);
            set.sepLayersHalf[3][idx + 3] = floatToHalf(0.55f);
        }
    }
    return set;
}

int main() {
    const TubeAssetSet assets = makeSyntheticAssets();
    const int W = 128;
    const int H = 96;

    LayoutParams lp;
    lp.frameWidth = W;
    lp.frameHeight = H;
    lp.assetWidth = assets.width;
    lp.assetHeight = assets.height;
    lp.digitCount = 1;
    lp.scale = 0.5f; // 48 px tall, 24 px wide, centered at (64, 48)
    lp.posX = 0.5f;
    lp.posY = 0.5f;
    lp.spacing = 0.05f;

    RenderParams rp;
    rp.width = W;
    rp.height = H;
    rp.layout = computeDisplayLayout(lp);
    rp.weights.activeDigitCount = 1;
    rp.colorSpace = OutputColorSpace::LinearRec709;
    rp.compositeOverBg = false;
    rp.glowIntensity = 0.0f;

    std::vector<float> dst(static_cast<size_t>(W * H * 4), 0.0f);
    const size_t centerIdx = (static_cast<size_t>(H / 2 * W + W / 2)) * 4;
    const size_t cornerIdx = 0;

    // 1. Blank (all weights 0) -> only base_off
    renderCpuFullFrame(assets, rp, nullptr, dst.data());
    CHECK_NEAR(dst[centerIdx + 0], 0.10f, 1e-3f);
    CHECK_NEAR(dst[centerIdx + 3], 0.50f, 1e-3f);
    CHECK_NEAR(dst[cornerIdx + 0], 0.0f, 1e-6f);
    CHECK_NEAR(dst[cornerIdx + 3], 0.0f, 1e-6f);

    // 2. Single illuminated digit 8 (delta_8 R = 18.0) -> base 0.1 + 18.0 = 18.1, alpha stays 0.5
    rp.weights.weights[0][8] = 1.0f;
    renderCpuFullFrame(assets, rp, nullptr, dst.data());
    CHECK_NEAR(dst[centerIdx + 0], 18.1f, 2e-2f);
    CHECK_NEAR(dst[centerIdx + 3], 0.50f, 1e-3f);

    // 3. Cross-fade: 0.3 * delta_4 (R=14) + 0.7 * delta_3 (R=13) -> 0.1 + 4.2 + 9.1 = 13.4
    rp.weights.weights[0].fill(0.0f);
    rp.weights.weights[0][4] = 0.3f;
    rp.weights.weights[0][3] = 0.7f;
    renderCpuFullFrame(assets, rp, nullptr, dst.data());
    CHECK_NEAR(dst[centerIdx + 0], 13.4f, 2e-2f);
    CHECK_NEAR(dst[centerIdx + 3], 0.50f, 1e-3f);

    // 4. Glow enabled radiates softly outside the tube bbox (e.g., 4px outside rect.x1)
    const int outsideX = static_cast<int>(rp.layout.rects[0].x1) + 4;
    const size_t outsideIdx = (static_cast<size_t>(H / 2 * W + outsideX)) * 4;
    CHECK_NEAR(dst[outsideIdx + 0], 0.0f, 1e-6f); // zero spillover with glow == 0

    rp.glowIntensity = 0.5f;
    renderCpuFullFrame(assets, rp, nullptr, dst.data());
    CHECK(dst[outsideIdx + 0] > 0.05f); // positive neon halo outside tube!

    // 5. Semi-transparent glass compositing over background (with glow == 0)
    rp.glowIntensity = 0.0f;
    rp.compositeOverBg = true;
    std::vector<float> bg(static_cast<size_t>(W * H * 4), 0.0f);
    for (int i = 0; i < W * H; ++i) {
        bg[i * 4 + 0] = 0.4f;
        bg[i * 4 + 1] = 0.6f;
        bg[i * 4 + 2] = 0.8f;
        bg[i * 4 + 3] = 1.0f;
    }
    renderCpuFullFrame(assets, rp, bg.data(), dst.data());
    // Untouched corner equals bg bit-identically
    CHECK(dst[cornerIdx + 0] == 0.4f && dst[cornerIdx + 1] == 0.6f && dst[cornerIdx + 2] == 0.8f);
    // Center: fg.r (13.4) + bg.r (0.4) * (1 - 0.5) = 13.6
    CHECK_NEAR(dst[centerIdx + 0], 13.6f, 2e-2f);
    CHECK_NEAR(dst[centerIdx + 3], 1.0f, 1e-4f);

    // 6. ColonBulb and DecimalBulb slots (lit vs unlit glass-only)
    {
        LayoutParams sp = lp;
        sp.sepWidth = assets.sepWidth;
        sp.sepHeight = assets.sepHeight;
        sp.slotCount = 3;
        sp.slotKinds = {SlotKind::ColonBulb, SlotKind::BlankGap, SlotKind::DecimalBulb};

        RenderParams srp;
        srp.width = W;
        srp.height = H;
        srp.layout = computeDisplayLayout(sp);
        srp.weights.activeDigitCount = 3;
        srp.weights.slotKinds = sp.slotKinds;
        srp.weights.weights[0][0] = 0.5f; // Half-lit colon -> 0.15 + 0.5 * 30.0 = 15.15, alpha 0.6
        srp.weights.weights[2][0] = 0.0f; // Unlit decimal -> 0.12 only, alpha 0.55
        srp.colorSpace = OutputColorSpace::LinearRec709;
        srp.compositeOverBg = false;
        srp.glowIntensity = 0.0f;

        renderCpuFullFrame(assets, srp, nullptr, dst.data());
        const int cx0 = static_cast<int>(0.5f * (srp.layout.rects[0].x0 + srp.layout.rects[0].x1));
        const int cx1 = static_cast<int>(0.5f * (srp.layout.rects[1].x0 + srp.layout.rects[1].x1));
        const int cx2 = static_cast<int>(0.5f * (srp.layout.rects[2].x0 + srp.layout.rects[2].x1));
        const size_t i0 = (static_cast<size_t>(H / 2 * W + cx0)) * 4;
        const size_t i1 = (static_cast<size_t>(H / 2 * W + cx1)) * 4;
        const size_t i2 = (static_cast<size_t>(H / 2 * W + cx2)) * 4;

        CHECK_NEAR(dst[i0 + 0], 15.15f, 5e-2f);
        CHECK_NEAR(dst[i0 + 3], 0.60f, 5e-3f);
        CHECK_NEAR(dst[i1 + 3], 0.0f, 1e-6f); // BlankGap renders nothing
        CHECK_NEAR(dst[i2 + 0], 0.12f, 5e-3f); // Unlit decimal shows glass only
        CHECK_NEAR(dst[i2 + 3], 0.55f, 5e-3f);
    }

    // 7. Built-in 2.5D PBR Metal Frame (bezel, backing cavity, screws, pointers, drop shadow, 4-way flanges, labels)
    {
        RenderParams frp;
        frp.width = W;
        frp.height = H;
        frp.layout = computeDisplayLayout(lp);
        frp.weights.activeDigitCount = 1;
        frp.weights.weights[0][5] = 1.0f;
        frp.colorSpace = OutputColorSpace::Rec709Gamma24;
        frp.compositeOverBg = false;
        frp.glowIntensity = 0.0f;
        frp.frame.enabled = true;
        frp.frame.crinkleAmount = 0.0f; // Pure flat gunmetal for exact midpoint color check
        frp.frame.showScrews = true;
        frp.frame.showPointers = true;
        frp.frame.glassGlare = 0.0f;

        renderCpuFullFrame(assets, frp, nullptr, dst.data());

        const MetalFrameGeometry fg = computeMetalFrameGeometry(frp.layout, frp.frame);
        CHECK(fg.valid);

        // Far corner outside drop shadow stays transparent
        CHECK_NEAR(dst[cornerIdx + 3], 0.0f, 1e-5f);

        // Mid-point of left flange (between outer left and window left, at vertical center) is opaque cast gunmetal
        const int bezelX = static_cast<int>(fg.cx - 0.5f * fg.winW - 0.5f * fg.padLeftPx);
        const int bezelY = static_cast<int>(fg.cy);
        const size_t bezIdx = (static_cast<size_t>(bezelY * W + bezelX)) * 4;
        CHECK_NEAR(dst[bezIdx + 3], 1.0f, 1e-3f);
        CHECK_NEAR(dst[bezIdx + 0], frp.frame.metalColorR, 0.06f);
        CHECK_NEAR(dst[bezIdx + 1], frp.frame.metalColorG, 0.06f);
        CHECK_NEAR(dst[bezIdx + 2], frp.frame.metalColorB, 0.06f);

        // Inside the window near the bottom edge (outside tube glass, inside cavity) is dark opaque cavity
        const int cavX = static_cast<int>(fg.cx);
        const int cavY = static_cast<int>(fg.cy - 0.5f * fg.winH + 2.0f);
        const size_t cavIdx = (static_cast<size_t>(cavY * W + cavX)) * 4;
        CHECK_NEAR(dst[cavIdx + 3], 1.0f, 1e-3f);
        CHECK(dst[cavIdx + 0] < 0.05f && dst[cavIdx + 1] < 0.05f);

        // Just outside bottom-right outer edge has non-zero outer drop shadow alpha
        const int dsX = static_cast<int>(fg.outerCx + 0.5f * fg.outerW + 2.0f);
        const int dsY = static_cast<int>(fg.outerCy - 0.5f * fg.outerH - 2.0f);
        if (dsX >= 0 && dsX < W && dsY >= 0 && dsY < H) {
            const size_t dsIdx = (static_cast<size_t>(dsY * W + dsX)) * 4;
            CHECK(dst[dsIdx + 3] > 0.01f);
        }

        // Low Window Height (0.2) + Frame Y Offset shifts cy cleanly while preserving bezel thickness
        frp.frame.windowHeight = 0.2f;
        frp.frame.windowYOffset = 0.15f;
        const MetalFrameGeometry fgLow = computeMetalFrameGeometry(frp.layout, frp.frame);
        CHECK_NEAR(fgLow.winH, fg.winH * 0.2f, 1e-2f);
        CHECK_NEAR(fgLow.cy, fg.cy + 0.15f * frp.layout.tubeHeightPx, 1e-2f);
        CHECK_NEAR(fgLow.padLeftPx, fg.padLeftPx, 1e-2f);

        // 8. Asymmetric 4-way flanges keep corner screws locked to the outer corners
        MetalFrameParams asym = frp.frame;
        asym.windowHeight = 1.0f;
        asym.windowYOffset = 0.0f;
        asym.padTop = 0.20f;
        asym.padBottom = 0.05f;
        asym.padLeft = 0.15f;
        asym.padRight = 0.06f;
        const MetalFrameGeometry fgAsym = computeMetalFrameGeometry(frp.layout, asym);
        CHECK(fgAsym.valid);
        const float outerTop    = fgAsym.outerCy + 0.5f * fgAsym.outerH;
        const float outerBottom = fgAsym.outerCy - 0.5f * fgAsym.outerH;
        const float outerLeft   = fgAsym.outerCx - 0.5f * fgAsym.outerW;
        const float outerRight  = fgAsym.outerCx + 0.5f * fgAsym.outerW;
        const float idealIns    = 1.45f * fgAsym.bevelPx + 0.68f * fgAsym.screwDiamPx;
        // Top & left flanges are wide (> 2 * idealIns), so TL screw stays locked at idealIns from outer corner
        CHECK_NEAR(outerTop - fgAsym.screwY[0], idealIns, 1e-2f);
        CHECK_NEAR(fgAsym.screwX[0] - outerLeft, idealIns, 1e-2f);
        // Bottom & right screws stay inside their narrower flanges
        CHECK(fgAsym.screwY[3] > outerBottom && fgAsym.screwY[3] < fgAsym.cy - 0.5f * fgAsym.winH);
        CHECK(fgAsym.screwX[3] < outerRight  && fgAsym.screwX[3] > fgAsym.cx + 0.5f * fgAsym.winW);

        // 9. CoreText LabelRasterizer bottom-up orientation & anchor placement
        auto rasterL = rasterizeFrameLabel("L", 0, "", 48.0f, 1.0f, LabelAppearance::EngravedStamped, 1080.0f);
        CHECK(rasterL && rasterL->valid());
        double bottomInk = 0.0, topInk = 0.0;
        const int midY = rasterL->height / 2;
        for (int y = 0; y < rasterL->height; ++y) {
            for (int x = 0; x < rasterL->width; ++x) {
                const float cov = rasterL->rgData[(static_cast<size_t>(y) * rasterL->width + x) * 2];
                if (y < midY) bottomInk += cov;
                else topInk += cov;
            }
        }
        // In OpenFX bottom-up coords, capital "L" has its horizontal foot at low Y -> bottomInk > topInk
        CHECK(bottomInk > topInk * 1.25);

        // Label Position anchors auto-center on the requested flange
        asym.labelText = "TEST";
        asym.labelAnchor = LabelAnchor::TopFlange;
        const MetalFrameGeometry fgTopLbl = computeMetalFrameGeometry(frp.layout, asym);
        CHECK(fgTopLbl.labelRaster && fgTopLbl.labelRaster->valid());
        CHECK(fgTopLbl.labelCy > fgTopLbl.cy + 0.5f * fgTopLbl.winH);

        asym.labelAnchor = LabelAnchor::BottomFlange;
        const MetalFrameGeometry fgBotLbl = computeMetalFrameGeometry(frp.layout, asym);
        CHECK(fgBotLbl.labelCy < fgBotLbl.cy - 0.5f * fgBotLbl.winH);
    }

    std::cout << "test_cpu_renderer PASSED\n";
    return 0;
}
