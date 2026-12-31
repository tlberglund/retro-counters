#pragma once

#include "AssetLoader.h"
#include "ColorTransform.h"
#include "DigitAnimator.h"
#include "Layout.h"
#include "MetalFrame.h"

#include <vector>

namespace nixie {

struct RenderParams {
    int width = 0;
    int height = 0;
    DisplayLayout layout;
    TubeWeights weights;
    MetalFrameParams frame;
    float filamentBrightness = 1.0f;
    float tubeAmbient = 1.0f;
    float glowIntensity = 0.0f;
    OutputColorSpace colorSpace = OutputColorSpace::Rec709Gamma24;
    bool compositeOverBg = false;
};

// Shared bloom constants (mirrored identically in MetalKernel.mm)
static constexpr float kBloomThreshold = 0.8f;
static constexpr float kBloomGainScale = 0.25f;
static constexpr int kBloomRadius = 8;

// Precomputed intermediate buffers when glowIntensity > 0 on CPU path.
struct CpuBloomState {
    int fullWidth = 0;
    int fullHeight = 0;
    int bloomWidth = 0;
    int bloomHeight = 0;
    std::vector<Float4> linearTube;   // fullWidth * fullHeight
    std::vector<Float3> blurredGlow;  // bloomWidth * bloomHeight
};

// Evaluates linear Rec.709 tube RGBA at pixel (px, py) in OpenFX bottom-up coordinates.
Float4 synthesizeTubePixel(const TubeAssetSet& assets,
                           const RenderParams& params,
                           int px,
                           int py);

// Prepares linear tube + quarter-res separable Gaussian bloom buffers for the full frame.
// Call once when params.glowIntensity > 1e-5f before invoking renderCpuWindow().
void prepareCpuBloom(const TubeAssetSet& assets,
                     const RenderParams& params,
                     CpuBloomState& bloomOut);

// Renders a rectangular window [x1, x2) x [y1, y2) into dstRGBA (float4 per pixel, row-major
// bottom-up OpenFX layout). `srcRGBA` may be nullptr when `compositeOverBg == false`.
// `srcRowBytes` / `dstRowBytes` allow arbitrary OpenFX row strides (pass width*16 for tightly packed).
void renderCpuWindow(const TubeAssetSet& assets,
                     const RenderParams& params,
                     const CpuBloomState* bloomState,
                     const float* srcRGBA,
                     int srcRowFloats,
                     float* dstRGBA,
                     int dstRowFloats,
                     int x1, int y1, int x2, int y2);

// Convenience full-frame entry point for offline rendering and tests (tightly packed float4 buffers).
void renderCpuFullFrame(const TubeAssetSet& assets,
                        const RenderParams& params,
                        const float* srcRGBA,
                        float* dstRGBA);

} // namespace nixie
