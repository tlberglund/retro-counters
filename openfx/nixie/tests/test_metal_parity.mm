#import <Metal/Metal.h>

#include "AssetLoader.h"
#include "CpuRenderer.h"
#include "MetalKernel.h"

#include <cmath>
#include <cstring>
#include <iostream>
#include <vector>

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (!(cond)) {                                                                      \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond << "\n";   \
            return 1;                                                                       \
        }                                                                                   \
    } while (0)

using namespace nixie;

static TubeAssetSet makeParityAssets() {
    TubeAssetSet set;
    set.width = 32;
    set.height = 64;
    set.sourceDir = "parity";
    set.cacheKey = "parity:32x64";
    const size_t n = static_cast<size_t>(set.width * set.height * 4);
    for (int i = 0; i < kNumAssetLayers; ++i) {
        set.layersHalf[i].assign(n, floatToHalf(0.0f));
    }

    for (int y = 0; y < set.height; ++y) {
        for (int x = 0; x < set.width; ++x) {
            const size_t idx = (static_cast<size_t>(y * set.width + x)) * 4;
            const bool inside = (x >= 4 && x <= 27 && y >= 4 && y <= 59);
            if (inside) {
                const float gx = static_cast<float>(x) / 31.0f;
                const float gy = static_cast<float>(y) / 63.0f;
                set.layersHalf[0][idx + 0] = floatToHalf(0.05f + 0.15f * gx);
                set.layersHalf[0][idx + 1] = floatToHalf(0.04f + 0.12f * gy);
                set.layersHalf[0][idx + 2] = floatToHalf(0.03f + 0.08f * gx);
                set.layersHalf[0][idx + 3] = floatToHalf(x >= 8 && x <= 23 ? 0.95f : 0.45f);
            }
            const bool core = (x >= 10 && x <= 21 && y >= 18 && y <= 45);
            if (core) {
                for (int d = 0; d < 10; ++d) {
                    set.layersHalf[1 + d][idx + 0] = floatToHalf(20.0f + static_cast<float>(d));
                    set.layersHalf[1 + d][idx + 1] = floatToHalf(5.0f + 0.2f * static_cast<float>(d));
                    set.layersHalf[1 + d][idx + 2] = floatToHalf(0.25f);
                    set.layersHalf[1 + d][idx + 3] = floatToHalf(1.0f);
                }
            }
        }
    }
    set.sepWidth = 12;
    set.sepHeight = 64;
    set.hasSeparators = true;
    const size_t sepN = static_cast<size_t>(set.sepWidth * set.sepHeight * 4);
    for (int i = 0; i < kNumSepLayers; ++i) {
        set.sepLayersHalf[i].assign(sepN, floatToHalf(0.0f));
    }
    for (int y = 12; y <= 51; ++y) {
        for (int x = 2; x <= 9; ++x) {
            const size_t idx = (static_cast<size_t>(y * set.sepWidth + x)) * 4;
            set.sepLayersHalf[0][idx + 0] = floatToHalf(0.10f);
            set.sepLayersHalf[0][idx + 1] = floatToHalf(0.08f);
            set.sepLayersHalf[0][idx + 2] = floatToHalf(0.06f);
            set.sepLayersHalf[0][idx + 3] = floatToHalf(0.65f);
            set.sepLayersHalf[1][idx + 0] = floatToHalf(36.0f);
            set.sepLayersHalf[1][idx + 1] = floatToHalf(6.0f);
            set.sepLayersHalf[1][idx + 2] = floatToHalf(0.3f);
            set.sepLayersHalf[1][idx + 3] = floatToHalf(0.65f);
            set.sepLayersHalf[2][idx + 0] = floatToHalf(0.09f);
            set.sepLayersHalf[2][idx + 1] = floatToHalf(0.07f);
            set.sepLayersHalf[2][idx + 2] = floatToHalf(0.05f);
            set.sepLayersHalf[2][idx + 3] = floatToHalf(0.60f);
            set.sepLayersHalf[3][idx + 0] = floatToHalf(32.0f);
            set.sepLayersHalf[3][idx + 1] = floatToHalf(5.2f);
            set.sepLayersHalf[3][idx + 2] = floatToHalf(0.25f);
            set.sepLayersHalf[3][idx + 3] = floatToHalf(0.60f);
        }
    }
    return set;
}

int main() {
    @autoreleasepool {
        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        CHECK(device != nil);
        id<MTLCommandQueue> queue = [device newCommandQueue];
        CHECK(queue != nil);

        const TubeAssetSet assets = makeParityAssets();
        const int W = 192;
        const int H = 128;
        const size_t numFloats = static_cast<size_t>(W * H * 4);
        const size_t bufBytes = numFloats * sizeof(float);

        std::vector<float> bg(numFloats);
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                const size_t idx = (static_cast<size_t>(y * W + x)) * 4;
                bg[idx + 0] = 0.2f + 0.3f * (static_cast<float>(x) / static_cast<float>(W));
                bg[idx + 1] = 0.15f + 0.25f * (static_cast<float>(y) / static_cast<float>(H));
                bg[idx + 2] = 0.35f;
                bg[idx + 3] = 1.0f;
            }
        }

        id<MTLBuffer> srcMetal = [device newBufferWithBytes:bg.data() length:bufBytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> dstMetal = [device newBufferWithLength:bufBytes options:MTLResourceStorageModeShared];

        LayoutParams lp;
        lp.frameWidth = W;
        lp.frameHeight = H;
        lp.assetWidth = assets.width;
        lp.assetHeight = assets.height;
        lp.sepWidth = assets.sepWidth;
        lp.sepHeight = assets.sepHeight;
        lp.slotCount = 5;
        lp.slotKinds = {
            SlotKind::DigitTube,
            SlotKind::ColonBulb,
            SlotKind::DigitTube,
            SlotKind::DecimalBulb,
            SlotKind::DigitTube,
        };
        lp.scale = 0.6f;
        lp.posX = 0.5f;
        lp.posY = 0.5f;
        lp.spacing = 0.08f;
        lp.separatorSpacing = 0.08f;

        struct Case {
            const char* name;
            OutputColorSpace cs;
            float glow;
            bool composite;
            bool metalFrame;
            bool showPointers;
            bool asymFlange;
            const char* labelText;
            LabelAnchor labelAnchor;
            LabelAppearance labelApp;
            float maxTol;
        };

        const Case cases[] = {
            {"Rec709_Gen_NoGlow",          OutputColorSpace::Rec709Gamma24, 0.0f,  false, false, false, false, "",         LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    5e-3f},
            {"Rec709_Filter_Glow",         OutputColorSpace::Rec709Gamma24, 0.4f,  true,  false, false, false, "",         LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    8e-3f},
            {"SRGB_Filter_NoGlow",         OutputColorSpace::SRGB,          0.0f,  true,  false, false, false, "",         LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    5e-3f},
            {"Lin709_Gen_Glow",            OutputColorSpace::LinearRec709,  0.3f,  false, false, false, false, "",         LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    1.5e-2f},
            {"DWG_Filter_NoGlow",          OutputColorSpace::DaVinciWideGamutIntermediate, 0.0f, true, false, false, false, "", LabelAnchor::TopFlange, LabelAppearance::EngravedStamped,   5e-3f},
            {"ACEScct_Filter_Glow",        OutputColorSpace::ACEScct,       0.35f, true,  false, false, false, "",         LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    8e-3f},
            {"Frame_Rec709_Gen_NoGlow",    OutputColorSpace::Rec709Gamma24, 0.0f,  false, true,  true,  false, "",         LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    5e-3f},
            {"Frame_Rec709_Filter_Glow",   OutputColorSpace::Rec709Gamma24, 0.4f,  true,  true,  false, false, "",         LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    8e-3f},
            {"Frame_DWG_Filter_Glow",      OutputColorSpace::DaVinciWideGamutIntermediate, 0.35f, true, true, true, false, "", LabelAnchor::TopFlange, LabelAppearance::EngravedStamped,    8e-3f},
            {"Frame_Asym_Engraved_Top",    OutputColorSpace::Rec709Gamma24, 0.0f,  false, true,  false, true,  "TIME",     LabelAnchor::TopFlange,    LabelAppearance::EngravedStamped,    5e-3f},
            {"Frame_Asym_PaintFill_Bot",   OutputColorSpace::Rec709Gamma24, 0.25f, true,  true,  false, true,  "SECONDS",  LabelAnchor::BottomFlange, LabelAppearance::EngravedPaintFill,  8e-3f},
            {"Frame_Asym_Embossed_Top",    OutputColorSpace::SRGB,          0.0f,  false, true,  false, true,  "IN-8",     LabelAnchor::TopFlange,    LabelAppearance::EmbossedRaised,     5e-3f},
            {"Frame_Asym_ThickEnamel_Bot", OutputColorSpace::Rec709Gamma24, 0.3f,  true,  true,  false, true,  "COUNTER",  LabelAnchor::BottomFlange, LabelAppearance::PaintedThickEnamel, 8e-3f},
        };

        std::vector<float> cpuOut(numFloats);

        for (const auto& tc : cases) {
            RenderParams rp;
            rp.width = W;
            rp.height = H;
            rp.layout = computeDisplayLayout(lp);
            rp.weights.activeDigitCount = 5;
            rp.weights.slotKinds = lp.slotKinds;
            rp.weights.weights[0][1] = 1.0f;
            rp.weights.weights[1][0] = 0.8f; // Lit colon bulb
            rp.weights.weights[2][4] = 0.4f;
            rp.weights.weights[2][7] = 0.6f;
            rp.weights.weights[3][0] = 1.0f; // Lit decimal bulb
            rp.weights.weights[4][9] = 1.0f;
            rp.filamentBrightness = 1.2f;
            rp.tubeAmbient = 0.9f;
            rp.glowIntensity = tc.glow;
            rp.colorSpace = tc.cs;
            rp.compositeOverBg = tc.composite;
            rp.frame.enabled = tc.metalFrame;
            rp.frame.showScrews = true;
            rp.frame.showPointers = tc.showPointers;
            if (tc.asymFlange) {
                rp.frame.padTop = 0.14f;
                rp.frame.padBottom = 0.12f;
                rp.frame.padLeft = 0.09f;
                rp.frame.padRight = 0.06f;
            }
            if (tc.labelText && tc.labelText[0] != '\0') {
                rp.frame.labelText = tc.labelText;
                rp.frame.labelAnchor = tc.labelAnchor;
                rp.frame.labelAppearance = tc.labelApp;
                rp.frame.labelSize = 0.055f;
            }

            renderCpuFullFrame(assets, rp, tc.composite ? bg.data() : nullptr, cpuOut.data());
            bool ok = runMetalRender(static_cast<void*>(queue), assets, rp,
                                     tc.composite ? static_cast<void*>(srcMetal) : nullptr, 0,
                                     static_cast<void*>(dstMetal), 0,
                                     true);
            CHECK(ok);

            const float* gpuOut = static_cast<const float*>([dstMetal contents]);
            float maxAbsErr = 0.0f;
            float maxRelErr = 0.0f;
            size_t worstIdx = 0;
            for (size_t i = 0; i < numFloats; ++i) {
                CHECK(std::isfinite(gpuOut[i]));
                const float err = std::abs(cpuOut[i] - gpuOut[i]);
                const float denom = std::max(1.0f, std::abs(cpuOut[i]));
                const float rel = err / denom;
                if (err > maxAbsErr) maxAbsErr = err;
                if (rel > maxRelErr) { maxRelErr = rel; worstIdx = i; }
            }
            const size_t wp = worstIdx / 4;
            std::cout << "  parity [" << tc.name << "] maxAbsErr=" << maxAbsErr
                      << " maxRelErr=" << maxRelErr << " (tol=" << tc.maxTol
                      << " at x=" << (wp % W) << ",y=" << (wp / W) << ",c=" << (worstIdx % 4)
                      << " cpu=" << cpuOut[worstIdx] << " gpu=" << gpuOut[worstIdx] << ")\n";
            CHECK(maxRelErr <= tc.maxTol);
        }

        [srcMetal release];
        [dstMetal release];
        [queue release];
        [device release];
        std::cout << "test_metal_parity PASSED\n";
        return 0;
    }
}
