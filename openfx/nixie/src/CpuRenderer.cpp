#include "CpuRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace nixie {

namespace {

// Normalized 17-tap Gaussian weights (radius = 8, sigma = 4.0)
constexpr std::array<float, kBloomRadius + 1> kGaussianHalfKernel = []() {
    // Precomputed exp(-i^2 / (2 * 4^2)) normalized across [-8..8]
    // Sum = 1 + 2*(0.9692332 + 0.8824969 + 0.7548396 + 0.6065307 + 0.4578334 + 0.3246525 + 0.2162652 + 0.1353353)
    //     = 9.6943736
    constexpr float invSum = 1.0f / 9.6943736f;
    return std::array<float, kBloomRadius + 1>{
        1.0000000f * invSum,
        0.9692332f * invSum,
        0.8824969f * invSum,
        0.7548396f * invSum,
        0.6065307f * invSum,
        0.4578334f * invSum,
        0.3246525f * invSum,
        0.2162652f * invSum,
        0.1353353f * invSum,
    };
}();

inline Float4 sampleLayerBilinear(const std::vector<uint16_t>& layer,
                                  int w,
                                  int h,
                                  float u,
                                  float v) {
    const float fx = u * static_cast<float>(w) - 0.5f;
    const float fy = v * static_cast<float>(h) - 0.5f;
    const float fxf = std::floor(fx);
    const float fyf = std::floor(fy);
    const float tx = fx - fxf;
    const float ty = fy - fyf;

    const int ix = static_cast<int>(fxf);
    const int iy = static_cast<int>(fyf);
    const int x0 = std::max(0, std::min(w - 1, ix));
    const int x1 = std::max(0, std::min(w - 1, ix + 1));
    const int y0 = std::max(0, std::min(h - 1, iy));
    const int y1 = std::max(0, std::min(h - 1, iy + 1));

    const size_t i00 = (static_cast<size_t>(y0) * static_cast<size_t>(w) + static_cast<size_t>(x0)) * 4;
    const size_t i10 = (static_cast<size_t>(y0) * static_cast<size_t>(w) + static_cast<size_t>(x1)) * 4;
    const size_t i01 = (static_cast<size_t>(y1) * static_cast<size_t>(w) + static_cast<size_t>(x0)) * 4;
    const size_t i11 = (static_cast<size_t>(y1) * static_cast<size_t>(w) + static_cast<size_t>(x1)) * 4;

    const float w00 = (1.0f - tx) * (1.0f - ty);
    const float w10 = tx * (1.0f - ty);
    const float w01 = (1.0f - tx) * ty;
    const float w11 = tx * ty;

    return {
        w00 * halfToFloat(layer[i00 + 0]) + w10 * halfToFloat(layer[i10 + 0]) +
            w01 * halfToFloat(layer[i01 + 0]) + w11 * halfToFloat(layer[i11 + 0]),
        w00 * halfToFloat(layer[i00 + 1]) + w10 * halfToFloat(layer[i10 + 1]) +
            w01 * halfToFloat(layer[i01 + 1]) + w11 * halfToFloat(layer[i11 + 1]),
        w00 * halfToFloat(layer[i00 + 2]) + w10 * halfToFloat(layer[i10 + 2]) +
            w01 * halfToFloat(layer[i01 + 2]) + w11 * halfToFloat(layer[i11 + 2]),
        w00 * halfToFloat(layer[i00 + 3]) + w10 * halfToFloat(layer[i10 + 3]) +
            w01 * halfToFloat(layer[i01 + 3]) + w11 * halfToFloat(layer[i11 + 3]),
    };
}

inline Float3 sampleBloomBilinear(const std::vector<Float3>& buf,
                                  int bw,
                                  int bh,
                                  float u,
                                  float v) {
    const float fx = u * static_cast<float>(bw) - 0.5f;
    const float fy = v * static_cast<float>(bh) - 0.5f;
    const float fxf = std::floor(fx);
    const float fyf = std::floor(fy);
    const float tx = fx - fxf;
    const float ty = fy - fyf;

    const int ix = static_cast<int>(fxf);
    const int iy = static_cast<int>(fyf);
    const int x0 = std::max(0, std::min(bw - 1, ix));
    const int x1 = std::max(0, std::min(bw - 1, ix + 1));
    const int y0 = std::max(0, std::min(bh - 1, iy));
    const int y1 = std::max(0, std::min(bh - 1, iy + 1));

    const Float3& c00 = buf[static_cast<size_t>(y0) * static_cast<size_t>(bw) + static_cast<size_t>(x0)];
    const Float3& c10 = buf[static_cast<size_t>(y0) * static_cast<size_t>(bw) + static_cast<size_t>(x1)];
    const Float3& c01 = buf[static_cast<size_t>(y1) * static_cast<size_t>(bw) + static_cast<size_t>(x0)];
    const Float3& c11 = buf[static_cast<size_t>(y1) * static_cast<size_t>(bw) + static_cast<size_t>(x1)];

    const float w00 = (1.0f - tx) * (1.0f - ty);
    const float w10 = tx * (1.0f - ty);
    const float w01 = (1.0f - tx) * ty;
    const float w11 = tx * ty;

    return {
        w00 * c00.r + w10 * c10.r + w01 * c01.r + w11 * c11.r,
        w00 * c00.g + w10 * c10.g + w01 * c01.g + w11 * c11.g,
        w00 * c00.b + w10 * c10.b + w01 * c01.b + w11 * c11.b,
    };
}

} // namespace

Float4 synthesizeTubePixel(const TubeAssetSet& assets,
                           const RenderParams& params,
                           int px,
                           int py) {
    const float pxCenter = static_cast<float>(px) + 0.5f;
    const float pyCenter = static_cast<float>(py) + 0.5f;

    Float4 acc{0.0f, 0.0f, 0.0f, 0.0f};
    const int n = params.layout.digitCount;

    for (int i = 0; i < n; ++i) {
        const SlotKind kind = params.layout.slotKinds[i];
        if (kind == SlotKind::BlankGap) {
            continue;
        }
        const TubeRect& rect = params.layout.rects[i];
        if (pxCenter < rect.x0 || pxCenter >= rect.x1 ||
            pyCenter < rect.y0 || pyCenter >= rect.y1) {
            continue;
        }

        float u = 0.0f;
        float v = 0.0f;
        pixelToAssetUV(pxCenter, pyCenter, rect, u, v);

        float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
        if (kind == SlotKind::DigitTube) {
            const Float4 base = sampleLayerBilinear(assets.layersHalf[0], assets.width, assets.height, u, v);
            r = params.tubeAmbient * base.r;
            g = params.tubeAmbient * base.g;
            b = params.tubeAmbient * base.b;
            a = std::max(0.0f, std::min(1.0f, base.a));

            for (int d = 0; d < kNumDigits; ++d) {
                const float wd = params.weights.weights[i][d];
                if (wd <= 1e-4f) continue;
                const Float4 delta = sampleLayerBilinear(assets.layersHalf[1 + d], assets.width, assets.height, u, v);
                const float scale = params.filamentBrightness * wd;
                r += scale * delta.r;
                g += scale * delta.g;
                b += scale * delta.b;
            }
        } else if ((kind == SlotKind::ColonBulb || kind == SlotKind::DecimalBulb) && assets.hasSeparators) {
            const int baseIdx = (kind == SlotKind::ColonBulb) ? 0 : 2;
            const int deltaIdx = baseIdx + 1;
            const Float4 base = sampleLayerBilinear(assets.sepLayersHalf[baseIdx], assets.sepWidth, assets.sepHeight, u, v);
            r = params.tubeAmbient * base.r;
            g = params.tubeAmbient * base.g;
            b = params.tubeAmbient * base.b;
            a = std::max(0.0f, std::min(1.0f, base.a));

            const float w = params.weights.weights[i][0];
            if (w > 1e-4f) {
                const Float4 delta = sampleLayerBilinear(assets.sepLayersHalf[deltaIdx], assets.sepWidth, assets.sepHeight, u, v);
                const float scale = params.filamentBrightness * w;
                r += scale * delta.r;
                g += scale * delta.g;
                b += scale * delta.b;
            }
        } else {
            continue;
        }

        const float invA = 1.0f - a;
        acc.r = r + acc.r * invA;
        acc.g = g + acc.g * invA;
        acc.b = b + acc.b * invA;
        acc.a = a + acc.a * invA;
    }

    return acc;
}

void prepareCpuBloom(const TubeAssetSet& assets,
                     const RenderParams& params,
                     CpuBloomState& bloomOut) {
    const int w = params.width;
    const int h = params.height;
    const int bw = std::max(1, (w + 3) / 4);
    const int bh = std::max(1, (h + 3) / 4);

    bloomOut.fullWidth = w;
    bloomOut.fullHeight = h;
    bloomOut.bloomWidth = bw;
    bloomOut.bloomHeight = bh;
    bloomOut.linearTube.resize(static_cast<size_t>(w) * static_cast<size_t>(h));

    // Pass 1: Synthesize linear HDR tube image (clipped to metal frame window when enabled)
    const MetalFrameGeometry frameGeom = computeMetalFrameGeometry(params.layout, params.frame);
    for (int y = 0; y < h; ++y) {
        const size_t rowBase = static_cast<size_t>(y) * static_cast<size_t>(w);
        const float pyCenter = static_cast<float>(y) + 0.5f;
        for (int x = 0; x < w; ++x) {
            Float4 p = synthesizeTubePixel(assets, params, x, y);
            if (frameGeom.valid) {
                const float wm = evaluateMetalFrameWindowMask(frameGeom, static_cast<float>(x) + 0.5f, pyCenter);
                p.r *= wm;
                p.g *= wm;
                p.b *= wm;
                p.a *= wm;
            }
            bloomOut.linearTube[rowBase + static_cast<size_t>(x)] = p;
        }
    }

    // Pass 2: Quarter-res downsample + bright threshold extraction
    std::vector<Float3> bright(static_cast<size_t>(bw) * static_cast<size_t>(bh));
    for (int qy = 0; qy < bh; ++qy) {
        for (int qx = 0; qx < bw; ++qx) {
            float sr = 0.0f, sg = 0.0f, sb = 0.0f;
            int count = 0;
            for (int dy = 0; dy < 4; ++dy) {
                const int fy = qy * 4 + dy;
                if (fy >= h) continue;
                const size_t rowBase = static_cast<size_t>(fy) * static_cast<size_t>(w);
                for (int dx = 0; dx < 4; ++dx) {
                    const int fx = qx * 4 + dx;
                    if (fx >= w) continue;
                    const Float4& p = bloomOut.linearTube[rowBase + static_cast<size_t>(fx)];
                    sr += p.r;
                    sg += p.g;
                    sb += p.b;
                    ++count;
                }
            }
            const float inv = (count > 0) ? (1.0f / static_cast<float>(count)) : 0.0f;
            bright[static_cast<size_t>(qy) * static_cast<size_t>(bw) + static_cast<size_t>(qx)] = {
                std::max(0.0f, sr * inv - kBloomThreshold),
                std::max(0.0f, sg * inv - kBloomThreshold),
                std::max(0.0f, sb * inv - kBloomThreshold),
            };
        }
    }

    // Pass 3a: Horizontal separable Gaussian blur
    std::vector<Float3> temp(static_cast<size_t>(bw) * static_cast<size_t>(bh));
    for (int y = 0; y < bh; ++y) {
        const size_t rowBase = static_cast<size_t>(y) * static_cast<size_t>(bw);
        for (int x = 0; x < bw; ++x) {
            float r = kGaussianHalfKernel[0] * bright[rowBase + static_cast<size_t>(x)].r;
            float g = kGaussianHalfKernel[0] * bright[rowBase + static_cast<size_t>(x)].g;
            float b = kGaussianHalfKernel[0] * bright[rowBase + static_cast<size_t>(x)].b;
            for (int k = 1; k <= kBloomRadius; ++k) {
                const int xl = std::max(0, x - k);
                const int xr = std::min(bw - 1, x + k);
                const float wk = kGaussianHalfKernel[k];
                const Float3& pl = bright[rowBase + static_cast<size_t>(xl)];
                const Float3& pr = bright[rowBase + static_cast<size_t>(xr)];
                r += wk * (pl.r + pr.r);
                g += wk * (pl.g + pr.g);
                b += wk * (pl.b + pr.b);
            }
            temp[rowBase + static_cast<size_t>(x)] = {r, g, b};
        }
    }

    // Pass 3b: Vertical separable Gaussian blur
    bloomOut.blurredGlow.resize(static_cast<size_t>(bw) * static_cast<size_t>(bh));
    for (int y = 0; y < bh; ++y) {
        for (int x = 0; x < bw; ++x) {
            const Float3& pc = temp[static_cast<size_t>(y) * static_cast<size_t>(bw) + static_cast<size_t>(x)];
            float r = kGaussianHalfKernel[0] * pc.r;
            float g = kGaussianHalfKernel[0] * pc.g;
            float b = kGaussianHalfKernel[0] * pc.b;
            for (int k = 1; k <= kBloomRadius; ++k) {
                const int yl = std::max(0, y - k);
                const int yr = std::min(bh - 1, y + k);
                const float wk = kGaussianHalfKernel[k];
                const Float3& pl = temp[static_cast<size_t>(yl) * static_cast<size_t>(bw) + static_cast<size_t>(x)];
                const Float3& pr = temp[static_cast<size_t>(yr) * static_cast<size_t>(bw) + static_cast<size_t>(x)];
                r += wk * (pl.r + pr.r);
                g += wk * (pl.g + pr.g);
                b += wk * (pl.b + pr.b);
            }
            bloomOut.blurredGlow[static_cast<size_t>(y) * static_cast<size_t>(bw) + static_cast<size_t>(x)] = {r, g, b};
        }
    }
}

void renderCpuWindow(const TubeAssetSet& assets,
                     const RenderParams& params,
                     const CpuBloomState* bloomState,
                     const float* srcRGBA,
                     int srcRowFloats,
                     float* dstRGBA,
                     int dstRowFloats,
                     int x1, int y1, int x2, int y2) {
    const bool useBloom = (params.glowIntensity > 1e-5f) && bloomState != nullptr &&
                          bloomState->fullWidth == params.width &&
                          bloomState->fullHeight == params.height;
    const float glowGain = params.glowIntensity * kBloomGainScale;
    const float invW = 1.0f / static_cast<float>(std::max(1, params.width));
    const float invH = 1.0f / static_cast<float>(std::max(1, params.height));
    const MetalFrameGeometry frameGeom = computeMetalFrameGeometry(params.layout, params.frame);

    for (int y = y1; y < y2; ++y) {
        float* dstRow = dstRGBA + static_cast<size_t>(y) * static_cast<size_t>(dstRowFloats);
        const float* srcRow = srcRGBA
                                  ? (srcRGBA + static_cast<size_t>(y) * static_cast<size_t>(srcRowFloats))
                                  : nullptr;
        const float pyCenter = static_cast<float>(y) + 0.5f;

        for (int x = x1; x < x2; ++x) {
            const float pxCenter = static_cast<float>(x) + 0.5f;
            Float4 tubeLinear;
            Float3 glowLinear{0.0f, 0.0f, 0.0f};

            if (useBloom) {
                tubeLinear = bloomState->linearTube[static_cast<size_t>(y) * static_cast<size_t>(params.width) +
                                                    static_cast<size_t>(x)];
                const float u = pxCenter * invW;
                const float v = pyCenter * invH;
                const Float3 g = sampleBloomBilinear(bloomState->blurredGlow,
                                                     bloomState->bloomWidth,
                                                     bloomState->bloomHeight,
                                                     u, v);
                glowLinear = {g.r * glowGain, g.g * glowGain, g.b * glowGain};
            } else {
                tubeLinear = synthesizeTubePixel(assets, params, x, y);
                if (frameGeom.valid) {
                    const float wm = evaluateMetalFrameWindowMask(frameGeom, pxCenter, pyCenter);
                    tubeLinear.r *= wm;
                    tubeLinear.g *= wm;
                    tubeLinear.b *= wm;
                    tubeLinear.a *= wm;
                }
            }

            Float4 bg{0.0f, 0.0f, 0.0f, 0.0f};
            if (srcRow && params.compositeOverBg) {
                const size_t si = static_cast<size_t>(x) * 4;
                bg = {srcRow[si + 0], srcRow[si + 1], srcRow[si + 2], srcRow[si + 3]};
            }

            Float4 out;
            if (frameGeom.valid) {
                const MetalFrameSample fs = evaluateMetalFramePixel(frameGeom, params.frame, pxCenter, pyCenter);
                out = compositeMetalFramePixel(
                    tubeLinear, glowLinear, bg, params.compositeOverBg && srcRow != nullptr, params.colorSpace, fs);
            } else {
                out = transformAndCompositePixel(
                    tubeLinear, glowLinear, bg, params.compositeOverBg && srcRow != nullptr, params.colorSpace);
            }

            const size_t di = static_cast<size_t>(x) * 4;
            dstRow[di + 0] = out.r;
            dstRow[di + 1] = out.g;
            dstRow[di + 2] = out.b;
            dstRow[di + 3] = out.a;
        }
    }
}

void renderCpuFullFrame(const TubeAssetSet& assets,
                        const RenderParams& params,
                        const float* srcRGBA,
                        float* dstRGBA) {
    CpuBloomState bloom;
    const CpuBloomState* bloomPtr = nullptr;
    if (params.glowIntensity > 1e-5f) {
        prepareCpuBloom(assets, params, bloom);
        bloomPtr = &bloom;
    }
    const int rowFloats = params.width * 4;
    renderCpuWindow(assets, params, bloomPtr, srcRGBA, rowFloats, dstRGBA, rowFloats,
                    0, 0, params.width, params.height);
}

} // namespace nixie
