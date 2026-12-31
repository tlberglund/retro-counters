#pragma once

#include <array>

namespace nixie {

enum class OutputColorSpace : int {
    Rec709Gamma24 = 0,
    SRGB = 1,
    LinearRec709 = 2,
    DaVinciWideGamutIntermediate = 3,
    ACEScg = 4,
    ACEScct = 5,
};

struct Float3 {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
};

struct Float4 {
    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;
    float a = 0.0f;
};

bool isDisplayReferred(OutputColorSpace cs);

// Exact 3x3 linear chromaticity matrices (from linear Rec.709 D65)
Float3 linearRec709ToDWG(Float3 rgb);
Float3 linearRec709ToAP1(Float3 rgb);

// AgX-inspired display tone mapping: unbounded linear Rec.709 -> [0, 1] linear Rec.709
Float3 agxToneMapLinear(Float3 rgb);

// Transfer functions (OETF and inverse OETF)
Float3 encodeTransfer(Float3 linearRgb, OutputColorSpace cs);
Float3 decodeTransfer(Float3 encodedRgb, OutputColorSpace cs);

// Transforms linear Rec.709 tube RGBA (with optional separate linear glow RGB) and
// optionally composites premultiplied Over an encoded background pixel `bgEncoded`.
// When `compositeOverBg` is true and both `tubeLinear.a == 0` and `glowLinear == 0`,
// returns `bgEncoded` bit-identically.
Float4 transformAndCompositePixel(Float4 tubeLinearRec709,
                                  Float3 glowLinearRec709,
                                  Float4 bgEncoded,
                                  bool compositeOverBg,
                                  OutputColorSpace cs);

} // namespace nixie
