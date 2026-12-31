#include "ColorTransform.h"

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
    // 1. OETF / inverse OETF round-trip across all color spaces
    const OutputColorSpace spaces[] = {
        OutputColorSpace::Rec709Gamma24,
        OutputColorSpace::SRGB,
        OutputColorSpace::LinearRec709,
        OutputColorSpace::DaVinciWideGamutIntermediate,
        OutputColorSpace::ACEScg,
        OutputColorSpace::ACEScct,
    };

    const float testVals[] = {0.0f, 0.001f, 0.005f, 0.02f, 0.18f, 0.5f, 0.95f};
    for (auto cs : spaces) {
        for (float v : testVals) {
            Float3 lin{v, v * 0.5f, v * 0.25f};
            Float3 enc = encodeTransfer(lin, cs);
            Float3 dec = decodeTransfer(enc, cs);
            CHECK_NEAR(dec.r, lin.r, 1e-4f);
            CHECK_NEAR(dec.g, lin.g, 1e-4f);
            CHECK_NEAR(dec.b, lin.b, 1e-4f);
        }
    }

    // 2. Scene-referred gamut matrices preserve neutral white (1,1,1) -> (1,1,1)
    {
        auto dwgW = linearRec709ToDWG({1.0f, 1.0f, 1.0f});
        CHECK_NEAR(dwgW.r, 1.0f, 1e-5f);
        CHECK_NEAR(dwgW.g, 1.0f, 1e-5f);
        CHECK_NEAR(dwgW.b, 1.0f, 1e-5f);

        auto ap1W = linearRec709ToAP1({1.0f, 1.0f, 1.0f});
        CHECK_NEAR(ap1W.r, 1.0f, 1e-5f);
        CHECK_NEAR(ap1W.g, 1.0f, 1e-5f);
        CHECK_NEAR(ap1W.b, 1.0f, 1e-5f);

        // Rec.709 pure red maps inside DWG and AP1 with R > G > B > 0
        auto dwgR = linearRec709ToDWG({1.0f, 0.0f, 0.0f});
        CHECK(dwgR.r > 0.5f && dwgR.g > 0.0f && dwgR.b > 0.0f);
        auto ap1R = linearRec709ToAP1({1.0f, 0.0f, 0.0f});
        CHECK(ap1R.r > 0.6f && ap1R.g > 0.0f && ap1R.b > 0.0f);
    }

    // 3. AgX tone-mapping: exact zero, monotonic luminance, warm incandescent core on R=28
    {
        auto blk = agxToneMapLinear({0.0f, 0.0f, 0.0f});
        CHECK(blk.r == 0.0f && blk.g == 0.0f && blk.b == 0.0f);

        auto bounce = agxToneMapLinear({0.34f, 0.038f, 0.001f});
        auto mid = agxToneMapLinear({3.0f, 0.78f, 0.035f});
        auto core = agxToneMapLinear({27.95f, 7.28f, 0.32f});

        // Monotonically increasing
        CHECK(bounce.r < mid.r && mid.r <= core.r);
        CHECK(bounce.g < mid.g && mid.g < core.g);
        // Core stays bounded in [0,1] and desaturates gently (B rises so it's warm white-gold, not harsh yellow)
        CHECK(core.r <= 1.0f && core.g <= 1.0f && core.b <= 1.0f);
        CHECK(core.r >= core.g && core.g > core.b && core.b > 0.5f);
    }

    // 4. Scene-referred modes preserve full HDR (> 1.0) without tone-mapping
    {
        Float4 hdrTube{28.0f, 7.2f, 0.32f, 1.0f};
        Float4 outLin = transformAndCompositePixel(hdrTube, {0, 0, 0}, {0, 0, 0, 0}, false, OutputColorSpace::LinearRec709);
        CHECK_NEAR(outLin.r, 28.0f, 1e-4f);
        CHECK_NEAR(outLin.g, 7.2f, 1e-4f);
        CHECK_NEAR(outLin.b, 0.32f, 1e-4f);

        Float4 outAces = transformAndCompositePixel(hdrTube, {0, 0, 0}, {0, 0, 0, 0}, false, OutputColorSpace::ACEScg);
        CHECK(outAces.r > 18.0f);
        CHECK(outAces.g > 8.0f);
    }

    // 5. Background passes through bit-identically where A == 0 and glow == 0
    {
        Float4 bg{0.42f, 0.61f, 0.83f, 1.0f};
        for (auto cs : spaces) {
            Float4 out = transformAndCompositePixel({0, 0, 0, 0}, {0, 0, 0}, bg, true, cs);
            CHECK(out.r == bg.r && out.g == bg.g && out.b == bg.b && out.a == bg.a);
        }
    }

    // 6. Premultiplied semi-transparent glass compositing (A = 0.4 -> 60% background radiance passes through)
    {
        Float4 glass{0.2f, 0.1f, 0.05f, 0.4f};
        Float4 bg{0.5f, 0.5f, 0.5f, 1.0f};
        Float4 out = transformAndCompositePixel(glass, {0, 0, 0}, bg, true, OutputColorSpace::LinearRec709);
        CHECK_NEAR(out.r, 0.2f + 0.5f * 0.6f, 1e-5f);
        CHECK_NEAR(out.g, 0.1f + 0.5f * 0.6f, 1e-5f);
        CHECK_NEAR(out.b, 0.05f + 0.5f * 0.6f, 1e-5f);
        CHECK_NEAR(out.a, 1.0f, 1e-5f);
    }

    std::cout << "test_color PASSED\n";
    return 0;
}
