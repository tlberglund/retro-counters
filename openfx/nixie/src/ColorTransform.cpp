#include "ColorTransform.h"

#include <algorithm>
#include <cmath>

namespace nixie {

namespace {

inline float clampf(float x, float lo, float hi) {
    return std::max(lo, std::min(hi, x));
}

inline float clamp01(float x) {
    return clampf(x, 0.0f, 1.0f);
}

// DaVinci Intermediate official constants
constexpr float kDI_A = 0.0075f;
constexpr float kDI_B = 7.0f;
constexpr float kDI_C = 0.07329248f;
constexpr float kDI_M = 10.44426855f;
constexpr float kDI_LinCut = 0.00262409f;
constexpr float kDI_LogCut = 0.02740668f;

// ACEScct (S-2016-001) official constants
constexpr float kACEScct_LinCut = 0.0078125f;
constexpr float kACEScct_LogCut = 0.155251141552511f;
constexpr float kACEScct_Slope = 10.5402377416545f;
constexpr float kACEScct_Offset = 0.0729055341958355f;

inline float encodeRec709Gamma24(float x) {
    return (x <= 0.0f) ? 0.0f : std::pow(x, 1.0f / 2.4f);
}

inline float decodeRec709Gamma24(float x) {
    return (x <= 0.0f) ? 0.0f : std::pow(x, 2.4f);
}

inline float encodeSRGB(float x) {
    if (x <= 0.0f) return 0.0f;
    if (x <= 0.0031308f) return 12.92f * x;
    return 1.055f * std::pow(x, 1.0f / 2.4f) - 0.055f;
}

inline float decodeSRGB(float x) {
    if (x <= 0.0f) return 0.0f;
    if (x <= 0.04045f) return x / 12.92f;
    return std::pow((x + 0.055f) / 1.055f, 2.4f);
}

inline float encodeDaVinciIntermediate(float x) {
    if (x <= kDI_LinCut) {
        return x * kDI_M;
    }
    return (std::log2(x + kDI_A) + kDI_B) * kDI_C;
}

inline float decodeDaVinciIntermediate(float x) {
    if (x <= kDI_LogCut) {
        return x / kDI_M;
    }
    return std::pow(2.0f, (x / kDI_C) - kDI_B) - kDI_A;
}

inline float encodeACEScct(float x) {
    if (x <= kACEScct_LinCut) {
        return kACEScct_Slope * x + kACEScct_Offset;
    }
    return (std::log2(x) + 9.72f) / 17.52f;
}

inline float decodeACEScct(float x) {
    if (x <= kACEScct_LogCut) {
        return (x - kACEScct_Offset) / kACEScct_Slope;
    }
    return std::pow(2.0f, x * 17.52f - 9.72f);
}

inline float agxContrastPoly(float x) {
    const float x2 = x * x;
    const float x4 = x2 * x2;
    return 15.5f * x4 * x2
         - 40.14f * x4 * x
         + 31.96f * x4
         - 6.868f * x2 * x
         + 0.4298f * x2
         + 0.1191f * x
         - 0.00232f;
}

} // namespace

bool isDisplayReferred(OutputColorSpace cs) {
    return cs == OutputColorSpace::Rec709Gamma24 || cs == OutputColorSpace::SRGB;
}

Float3 linearRec709ToDWG(Float3 rgb) {
    return {
        0.5627675f * rgb.r + 0.3235166f * rgb.g + 0.1137160f * rgb.b,
        0.0777546f * rgb.r + 0.7495773f * rgb.g + 0.1726680f * rgb.b,
        0.0646692f * rgb.r + 0.1919987f * rgb.g + 0.7433321f * rgb.b,
    };
}

Float3 linearRec709ToAP1(Float3 rgb) {
    // Rec.709 (D65) -> ACES AP1 (D60) with Bradford chromatic adaptation
    return {
        0.6130974f * rgb.r + 0.3395231f * rgb.g + 0.0473795f * rgb.b,
        0.0701937f * rgb.r + 0.9163539f * rgb.g + 0.0134524f * rgb.b,
        0.0206156f * rgb.r + 0.1095698f * rgb.g + 0.8698146f * rgb.b,
    };
}

Float3 agxToneMapLinear(Float3 rgb) {
    const float r0 = std::max(0.0f, rgb.r);
    const float g0 = std::max(0.0f, rgb.g);
    const float b0 = std::max(0.0f, rgb.b);
    if (r0 == 0.0f && g0 == 0.0f && b0 == 0.0f) {
        return {0.0f, 0.0f, 0.0f};
    }

    // AgX inset matrix
    float r = 0.842479062253094f * r0 + 0.0784335999999992f * g0 + 0.0792237451477643f * b0;
    float g = 0.0423282422610123f * r0 + 0.878468636469772f  * g0 + 0.0791661274605434f * b0;
    float b = 0.0423756549057051f * r0 + 0.0784336f          * g0 + 0.879142973793104f  * b0;

    constexpr float minEv = -12.47393f;
    constexpr float maxEv = 4.026069f;
    constexpr float invRange = 1.0f / (maxEv - minEv);

    r = clamp01((std::log2(std::max(r, 1e-10f)) - minEv) * invRange);
    g = clamp01((std::log2(std::max(g, 1e-10f)) - minEv) * invRange);
    b = clamp01((std::log2(std::max(b, 1e-10f)) - minEv) * invRange);

    r = agxContrastPoly(r);
    g = agxContrastPoly(g);
    b = agxContrastPoly(b);

    // AgX outset matrix
    float or_ = 1.19687900512017f   * r - 0.0980208811401368f * g - 0.0990297440797205f * b;
    float og_ = -0.0528968517574562f * r + 1.15190312990417f   * g - 0.0989611768448433f * b;
    float ob_ = -0.0529716355144438f * r - 0.0980434501171241f * g + 1.15107367264116f   * b;

    // AgX curve is display-encoded at gamma 2.2; linearize back to [0, 1] linear Rec.709
    return {
        std::pow(clamp01(or_), 2.2f),
        std::pow(clamp01(og_), 2.2f),
        std::pow(clamp01(ob_), 2.2f),
    };
}

Float3 encodeTransfer(Float3 linearRgb, OutputColorSpace cs) {
    switch (cs) {
        case OutputColorSpace::Rec709Gamma24:
            return {
                encodeRec709Gamma24(clamp01(linearRgb.r)),
                encodeRec709Gamma24(clamp01(linearRgb.g)),
                encodeRec709Gamma24(clamp01(linearRgb.b)),
            };
        case OutputColorSpace::SRGB:
            return {
                encodeSRGB(clamp01(linearRgb.r)),
                encodeSRGB(clamp01(linearRgb.g)),
                encodeSRGB(clamp01(linearRgb.b)),
            };
        case OutputColorSpace::LinearRec709:
        case OutputColorSpace::ACEScg:
            return linearRgb;
        case OutputColorSpace::DaVinciWideGamutIntermediate:
            return {
                encodeDaVinciIntermediate(linearRgb.r),
                encodeDaVinciIntermediate(linearRgb.g),
                encodeDaVinciIntermediate(linearRgb.b),
            };
        case OutputColorSpace::ACEScct:
            return {
                encodeACEScct(linearRgb.r),
                encodeACEScct(linearRgb.g),
                encodeACEScct(linearRgb.b),
            };
    }
    return linearRgb;
}

Float3 decodeTransfer(Float3 encodedRgb, OutputColorSpace cs) {
    switch (cs) {
        case OutputColorSpace::Rec709Gamma24:
            return {
                decodeRec709Gamma24(encodedRgb.r),
                decodeRec709Gamma24(encodedRgb.g),
                decodeRec709Gamma24(encodedRgb.b),
            };
        case OutputColorSpace::SRGB:
            return {
                decodeSRGB(encodedRgb.r),
                decodeSRGB(encodedRgb.g),
                decodeSRGB(encodedRgb.b),
            };
        case OutputColorSpace::LinearRec709:
        case OutputColorSpace::ACEScg:
            return encodedRgb;
        case OutputColorSpace::DaVinciWideGamutIntermediate:
            return {
                decodeDaVinciIntermediate(encodedRgb.r),
                decodeDaVinciIntermediate(encodedRgb.g),
                decodeDaVinciIntermediate(encodedRgb.b),
            };
        case OutputColorSpace::ACEScct:
            return {
                decodeACEScct(encodedRgb.r),
                decodeACEScct(encodedRgb.g),
                decodeACEScct(encodedRgb.b),
            };
    }
    return encodedRgb;
}

Float4 transformAndCompositePixel(Float4 tubeLinearRec709,
                                  Float3 glowLinearRec709,
                                  Float4 bgEncoded,
                                  bool compositeOverBg,
                                  OutputColorSpace cs) {
    const float tubeAlpha = clamp01(tubeLinearRec709.a);
    const bool hasTube = tubeAlpha > 0.0f ||
                         tubeLinearRec709.r > 0.0f ||
                         tubeLinearRec709.g > 0.0f ||
                         tubeLinearRec709.b > 0.0f;
    const bool hasGlow = glowLinearRec709.r > 1e-6f ||
                         glowLinearRec709.g > 1e-6f ||
                         glowLinearRec709.b > 1e-6f;

    if (!hasTube && !hasGlow) {
        return compositeOverBg ? bgEncoded : Float4{0.0f, 0.0f, 0.0f, 0.0f};
    }

    const Float3 combinedLinear709{
        std::max(0.0f, tubeLinearRec709.r) + std::max(0.0f, glowLinearRec709.r),
        std::max(0.0f, tubeLinearRec709.g) + std::max(0.0f, glowLinearRec709.g),
        std::max(0.0f, tubeLinearRec709.b) + std::max(0.0f, glowLinearRec709.b),
    };

    Float3 fgWorking{};
    if (isDisplayReferred(cs)) {
        fgWorking = agxToneMapLinear(combinedLinear709);
    } else if (cs == OutputColorSpace::DaVinciWideGamutIntermediate) {
        fgWorking = linearRec709ToDWG(combinedLinear709);
    } else if (cs == OutputColorSpace::ACEScg || cs == OutputColorSpace::ACEScct) {
        fgWorking = linearRec709ToAP1(combinedLinear709);
    } else {
        fgWorking = combinedLinear709;
    }

    if (compositeOverBg) {
        const Float3 bgLin = decodeTransfer({bgEncoded.r, bgEncoded.g, bgEncoded.b}, cs);
        const float invA = 1.0f - tubeAlpha;
        const Float3 compLin{
            fgWorking.r + bgLin.r * invA,
            fgWorking.g + bgLin.g * invA,
            fgWorking.b + bgLin.b * invA,
        };
        const Float3 outEnc = encodeTransfer(compLin, cs);
        const float outA = clamp01(tubeAlpha + bgEncoded.a * invA);
        return {outEnc.r, outEnc.g, outEnc.b, outA};
    }

    const Float3 outEnc = encodeTransfer(fgWorking, cs);
    // Preserve exact tube alpha; where glow spills outside A == 0, keep premultiplied glow RGB
    // with a gentle alpha floor only when display-referred so Edit track compositors keep the halo visible.
    float outA = tubeAlpha;
    if (hasGlow && isDisplayReferred(cs)) {
        const float glowLuma = std::max({outEnc.r, outEnc.g, outEnc.b});
        outA = std::max(tubeAlpha, clamp01(glowLuma));
    }
    return {outEnc.r, outEnc.g, outEnc.b, outA};
}

} // namespace nixie
