#include "MetalFrame.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace nixie {

namespace {

inline float clampf(float x, float lo, float hi) {
    return std::max(lo, std::min(hi, x));
}

inline float clamp01(float x) {
    return clampf(x, 0.0f, 1.0f);
}

inline float smoothstepf(float edge0, float edge1, float x) {
    const float denom = edge1 - edge0;
    const float t = (denom > 1e-8f) ? clamp01((x - edge0) / denom) : ((x >= edge1) ? 1.0f : 0.0f);
    return t * t * (3.0f - 2.0f * t);
}

inline float mixf(float a, float b, float t) {
    return a + (b - a) * t;
}

inline Float3 mix3(Float3 a, Float3 b, float t) {
    const float c = clamp01(t);
    return {
        a.r + (b.r - a.r) * c,
        a.g + (b.g - a.g) * c,
        a.b + (b.b - a.b) * c,
    };
}

inline float sdRoundedBox(float px, float py, float cx, float cy, float w, float h, float r) {
    const float rr = std::max(0.0f, std::min(r, 0.5f * std::min(w, h)));
    const float hx = std::max(0.0f, 0.5f * w - rr);
    const float hy = std::max(0.0f, 0.5f * h - rr);
    const float dx = std::abs(px - cx) - hx;
    const float dy = std::abs(py - cy) - hy;
    const float ox = std::max(dx, 0.0f);
    const float oy = std::max(dy, 0.0f);
    const float outside = std::sqrt(ox * ox + oy * oy);
    const float inside = std::min(std::max(dx, dy), 0.0f);
    return outside + inside - rr;
}

inline float sdRotatedBox(float px, float py, float cx, float cy, float halfW, float halfH, float cosA, float sinA) {
    const float dx = px - cx;
    const float dy = py - cy;
    const float rx = dx * cosA + dy * sinA;
    const float ry = -dx * sinA + dy * cosA;
    const float bx = std::abs(rx) - halfW;
    const float by = std::abs(ry) - halfH;
    const float ox = std::max(bx, 0.0f);
    const float oy = std::max(by, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(bx, by), 0.0f);
}

inline float sdfMask(float d, float softPx) {
    const float e = std::max(0.5f, softPx);
    return 1.0f - smoothstepf(-e, e, d);
}

// C1 continuous 45-degree chamfer ramp with a micro-filleted shoulder into the flat top face.
inline float filletedChamfer(float t, float fillet) {
    const float s = clamp01(t);
    const float f = clampf(fillet, 0.02f, 0.45f);
    const float k = 1.0f / (1.0f - 0.5f * f);
    if (s <= 1.0f - f) {
        return k * s;
    }
    const float u = (1.0f - s) / f;
    return 1.0f - 0.5f * k * f * u * u;
}

// Pure integer-hash 2D value noise (bit-identical across CPU and Metal GPU).
inline uint32_t hash2i(int32_t x, int32_t y) {
    uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    return h ^ (h >> 16u);
}

inline float valueNoise2D(float x, float y) {
    const float fx = std::floor(x);
    const float fy = std::floor(y);
    const int32_t ix = static_cast<int32_t>(fx);
    const int32_t iy = static_cast<int32_t>(fy);
    const float tx = x - fx;
    const float ty = y - fy;
    // Quintic C2 Hermite curve eliminates grid creases in finite-difference surface normals
    const float ux = tx * tx * tx * (tx * (tx * 6.0f - 15.0f) + 10.0f);
    const float uy = ty * ty * ty * (ty * (ty * 6.0f - 15.0f) + 10.0f);

    constexpr float invMax = 1.0f / 4294967295.0f;
    const float v00 = static_cast<float>(hash2i(ix, iy)) * invMax;
    const float v10 = static_cast<float>(hash2i(ix + 1, iy)) * invMax;
    const float v01 = static_cast<float>(hash2i(ix, iy + 1)) * invMax;
    const float v11 = static_cast<float>(hash2i(ix + 1, iy + 1)) * invMax;

    const float a = v00 + (v10 - v00) * ux;
    const float b = v01 + (v11 - v01) * ux;
    return a + (b - a) * uy;
}

// Two-scale sand-cast / wrinkle-enamel height perturbation (domain-rotated & frequency-clamped).
// Returns centered value roughly in [-0.5, +0.5].
inline float evalWrinkleHeight(float u, float v, float scaleRef) {
    float coarse = 0.0f;
    float coarseNorm = 0.0f;
    {
        constexpr float kCoarseFreq[2] = {28.0f, 57.0f};
        constexpr float kCoarseAmp[2]  = {0.65f, 0.35f};
        constexpr float kCosR[2]       = {0.96592583f, 0.73135370f}; // 15 deg, 43 deg
        constexpr float kSinR[2]       = {0.25881905f, 0.68199836f};
        for (int i = 0; i < 2; ++i) {
            const float f = kCoarseFreq[i];
            const float fade = smoothstepf(1.6f, 3.4f, scaleRef / f);
            if (fade > 1e-4f) {
                const float ru = u * kCosR[i] - v * kSinR[i];
                const float rv = u * kSinR[i] + v * kCosR[i];
                const float n = valueNoise2D(ru * f + 7.3f * static_cast<float>(i),
                                             rv * f + 19.1f * static_cast<float>(i));
                coarse += (n - 0.5f) * kCoarseAmp[i] * fade;
                coarseNorm += kCoarseAmp[i] * fade;
            }
        }
        if (coarseNorm > 1e-4f) coarse /= coarseNorm;
    }

    float fine = 0.0f;
    float fineNorm = 0.0f;
    {
        constexpr float kFineFreq[3] = {165.0f, 335.0f, 680.0f};
        constexpr float kFineAmp[3]  = {0.52f, 0.32f, 0.16f};
        constexpr float kCosR[3]     = {0.92050485f, 0.79863551f, 0.32556815f}; // 23 deg, 37 deg, 71 deg
        constexpr float kSinR[3]     = {0.39073113f, 0.60181502f, 0.94551858f};
        for (int i = 0; i < 3; ++i) {
            const float f = kFineFreq[i];
            const float fade = smoothstepf(1.6f, 3.4f, scaleRef / f);
            if (fade > 1e-4f) {
                const float ru = u * kCosR[i] - v * kSinR[i];
                const float rv = u * kSinR[i] + v * kCosR[i];
                const float n = valueNoise2D(ru * f + 31.7f * static_cast<float>(i + 1),
                                             rv * f + 53.9f * static_cast<float>(i + 1));
                // Smoothly rounded ridged pebble profile matching hammered wrinkle enamel
                const float dn = n - 0.5f;
                const float ridged = 1.0f - 2.0f * std::sqrt(dn * dn + 0.008f);
                fine += (ridged - 0.44f) * kFineAmp[i] * fade;
                fineNorm += kFineAmp[i] * fade;
            }
        }
        if (fineNorm > 1e-4f) fine /= fineNorm;
    }

    return 0.18f * coarse + 0.82f * fine;
}

// Bilinear sampler for cached RG32Float LabelRaster (r = crisp coverage, g = smooth beveled height).
inline void sampleLabelRG(const LabelRaster* raster,
                          float lx,
                          float ly,
                          float& outCov,
                          float& outBevel) {
    if (!raster || !raster->valid()) {
        outCov = 0.0f;
        outBevel = 0.0f;
        return;
    }
    const int w = raster->width;
    const int h = raster->height;
    if (lx < -1.0f || ly < -1.0f || lx > static_cast<float>(w) + 1.0f || ly > static_cast<float>(h) + 1.0f) {
        outCov = 0.0f;
        outBevel = 0.0f;
        return;
    }
    const float fx = lx - 0.5f;
    const float fy = ly - 0.5f;
    const float fxf = std::floor(fx);
    const float fyf = std::floor(fy);
    const float tx = fx - fxf;
    const float ty = fy - fyf;
    const int ix = static_cast<int>(fxf);
    const int iy = static_cast<int>(fyf);

    auto fetch = [raster, w, h](int x, int y, float& r, float& g) {
        if (x < 0 || y < 0 || x >= w || y >= h) {
            r = 0.0f;
            g = 0.0f;
            return;
        }
        const size_t idx = (static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)) * 2;
        r = raster->rgData[idx + 0];
        g = raster->rgData[idx + 1];
    };

    float r00, g00, r10, g10, r01, g01, r11, g11;
    fetch(ix,     iy,     r00, g00);
    fetch(ix + 1, iy,     r10, g10);
    fetch(ix,     iy + 1, r01, g01);
    fetch(ix + 1, iy + 1, r11, g11);

    const float w00 = (1.0f - tx) * (1.0f - ty);
    const float w10 = tx * (1.0f - ty);
    const float w01 = (1.0f - tx) * ty;
    const float w11 = tx * ty;
    outCov   = w00 * r00 + w10 * r10 + w01 * r01 + w11 * r11;
    outBevel = w00 * g00 + w10 * g10 + w01 * g01 + w11 * g11;
}

// Exact screw slot angles matching Retro Rotary suite: TL 22, TR -34, BL 48, BR -15 deg
constexpr float kScrewCos[4] = {0.92718385f,  0.82903757f, 0.66913061f,  0.96592583f};
constexpr float kScrewSin[4] = {0.37460659f, -0.55919290f, 0.74314483f, -0.25881905f};

struct BezelHeightSample {
    float h = 0.0f;
    float hBase = 0.0f;
    float tOut = 0.0f;
    float tIn = 0.0f;
    float headMask = 0.0f;
    float csRingMask = 0.0f;
    float slotMask = 0.0f;
    float labelCov = 0.0f;
    float flatMask = 0.0f;
    float microNoise = 0.0f;
};

inline BezelHeightSample evalBezelHeight(const MetalFrameGeometry& geom,
                                         const MetalFrameParams& params,
                                         float px,
                                         float py) {
    BezelHeightSample out;
    const float dOuter = sdRoundedBox(px, py, geom.outerCx, geom.outerCy, geom.outerW, geom.outerH, geom.outerR);
    const float dWin   = sdRoundedBox(px, py, geom.cx, geom.cy, geom.winW, geom.winH, geom.winR);

    const float outerChamferW = std::max(1.25f, 1.25f * geom.bevelPx);
    const float innerChamferW = std::max(1.0f,  1.00f * geom.bevelPx);
    out.tOut = clamp01(-dOuter / outerChamferW);
    out.tIn  = clamp01(dWin / innerChamferW);

    const float filletOut = clampf(1.45f / outerChamferW, 0.08f, 0.28f);
    const float filletIn  = clampf(1.35f / innerChamferW, 0.08f, 0.28f);
    const float hOut = filletedChamfer(out.tOut, filletOut);
    const float hIn  = filletedChamfer(out.tIn,  filletIn);
    out.hBase = std::min(hOut, hIn);

    float h = out.hBase;

    // 1. Corner-locked countersinks + 3D domed slotted machine screws
    if (params.showScrews && geom.screwDiamPx > 1.0f) {
        const float R = 0.5f * geom.screwDiamPx;
        const float csR = R * 1.18f;
        const float cullR2 = (csR + 2.5f) * (csR + 2.5f);
        const float slotWall = std::max(1.1f, R * 0.06f);

        for (int i = 0; i < 4; ++i) {
            const float dx = px - geom.screwX[i];
            const float dy = py - geom.screwY[i];
            const float r2 = dx * dx + dy * dy;
            if (r2 > cullR2) continue;

            const float r = std::sqrt(r2);
            const float csWell = 1.0f - smoothstepf(R * 0.98f, csR, r);
            h -= 0.34f * csWell;

            // Crevice ring just around the screw head rim inside the countersink
            const float csRing = smoothstepf(R * 0.88f, R * 1.00f, r) * (1.0f - smoothstepf(R * 1.03f, csR, r));
            out.csRingMask = std::max(out.csRingMask, csRing);

            if (r <= R + 1.5f) {
                const float hM = sdfMask(r - R, 0.75f);
                if (hM > 1e-4f) {
                    const float rn = clamp01(r / std::max(1.0f, R));
                    const float dome = std::pow(std::max(0.0f, 1.0f - rn * rn), 0.58f);
                    float hScrew = out.hBase - 0.32f + 0.68f * dome;

                    const float dSlot = sdRotatedBox(px, py, geom.screwX[i], geom.screwY[i],
                                                     R * 1.04f, R * 0.145f, kScrewCos[i], kScrewSin[i]);
                    const float slotCarve = 1.0f - smoothstepf(-slotWall, slotWall * 0.45f, dSlot);
                    hScrew -= 0.48f * slotCarve;

                    h = mixf(h, hScrew, hM);
                    out.headMask = std::max(out.headMask, hM);
                    out.slotMask = std::max(out.slotMask, slotCarve * hM);
                }
            }
        }
    }

    // 2. 2.5D Frame Label height perturbation
    out.flatMask = smoothstepf(0.30f, 0.75f, out.hBase) * (1.0f - out.headMask);
    if (geom.labelRaster && geom.labelRaster->valid()) {
        float cov = 0.0f;
        float bevH = 0.0f;
        sampleLabelRG(geom.labelRaster.get(), px - geom.labelOriginX, py - geom.labelOriginY, cov, bevH);
        out.labelCov = cov;
        if (bevH > 1e-5f && out.flatMask > 1e-4f) {
            const float d = clampf(params.labelDepth, 0.0f, 2.0f);
            float hScale = -0.34f * d;
            if (params.labelAppearance == LabelAppearance::EngravedPaintFill) {
                hScale = -0.22f * d;
            } else if (params.labelAppearance == LabelAppearance::EmbossedRaised) {
                hScale = +0.30f * d;
            } else if (params.labelAppearance == LabelAppearance::PaintedThickEnamel) {
                hScale = +0.095f * d;
            }
            h += hScale * bevH * out.flatMask;
        }
    }

    // 3. Two-scale cast-iron wrinkle-enamel micro-bump (suppressed on screws and enamel/engraved labels)
    if (params.crinkleAmount > 1e-4f) {
        const float invScale = 1.0f / std::max(1.0f, geom.scaleRef);
        const float u = (px - geom.outerCx) * invScale;
        const float v = (py - geom.outerCy) * invScale;
        out.microNoise = evalWrinkleHeight(u, v, geom.scaleRef);

        float supp = 1.0f - out.headMask;
        if (out.labelCov > 1e-4f) {
            float lblSupp = 0.55f;
            if (params.labelAppearance == LabelAppearance::EmbossedRaised) {
                lblSupp = 0.15f;
            } else if (params.labelAppearance == LabelAppearance::PaintedThickEnamel) {
                lblSupp = 0.74f;
            }
            supp *= (1.0f - lblSupp * out.labelCov);
        }
        h += out.microNoise * (0.14f * clamp01(params.crinkleAmount)) * supp;
    }

    out.h = h;
    return out;
}

// Analytical studio softbox environment map evaluated in reflection direction (dx, dy, dz).
// `softness` acts as pre-filtered roughness (larger for cast iron, tighter for satin steel/enamel).
inline Float3 sampleStudioEnv(float rx, float ry, float softness) {
    // Cool dark negative-fill studio cyclorama base
    const float upGrad = clamp01(ry * 0.5f + 0.5f);
    Float3 env{
        0.085f + 0.055f * upGrad,
        0.095f + 0.060f * upGrad,
        0.115f + 0.070f * upGrad,
    };

    auto addSoftbox = [&](float cx, float cy, float hw, float hh, float cr, Float3 radiance) {
        const float d = sdRoundedBox(rx, ry, cx, cy, 2.0f * hw, 2.0f * hh, cr);
        const float m = 1.0f - smoothstepf(-softness * 0.35f, softness, d);
        env.r += radiance.r * m;
        env.g += radiance.g * m;
        env.b += radiance.b * m;
    };

    // 1. Primary warm-neutral top-left key softbox
    addSoftbox(-0.48f, 0.52f, 0.34f, 0.26f, 0.12f, {1.48f, 1.44f, 1.38f});
    // 2. Overhead studio strip light
    addSoftbox(0.06f, 0.88f, 0.62f, 0.14f, 0.08f, {1.26f, 1.28f, 1.32f});
    // 3. Left fill bounce card
    addSoftbox(-0.88f, -0.05f, 0.18f, 0.52f, 0.08f, {0.68f, 0.71f, 0.76f});
    // 4. Cool steely bottom-right kicker / rim softbox
    addSoftbox(0.64f, -0.58f, 0.32f, 0.24f, 0.12f, {0.52f, 0.66f, 0.90f});

    return env;
}

inline Float3 displayRgbToWorkingLinear(Float3 disp, OutputColorSpace cs) {
    if (isDisplayReferred(cs)) {
        return decodeTransfer(disp, cs);
    }
    // Scene-referred modes: decode Rec.709 display reflectance into linear Rec.709 then convert gamut
    const Float3 lin709 = decodeTransfer(disp, OutputColorSpace::Rec709Gamma24);
    if (cs == OutputColorSpace::DaVinciWideGamutIntermediate) {
        return linearRec709ToDWG(lin709);
    }
    if (cs == OutputColorSpace::ACEScg || cs == OutputColorSpace::ACEScct) {
        return linearRec709ToAP1(lin709);
    }
    return lin709;
}

inline Float3 linear709ToWorking(Float3 lin709, OutputColorSpace cs) {
    if (isDisplayReferred(cs)) {
        return agxToneMapLinear(lin709);
    }
    if (cs == OutputColorSpace::DaVinciWideGamutIntermediate) {
        return linearRec709ToDWG(lin709);
    }
    if (cs == OutputColorSpace::ACEScg || cs == OutputColorSpace::ACEScct) {
        return linearRec709ToAP1(lin709);
    }
    return lin709;
}

} // namespace

MetalFrameGeometry computeMetalFrameGeometry(const DisplayLayout& layout,
                                             const MetalFrameParams& params) {
    MetalFrameGeometry g;
    if (!params.enabled || layout.digitCount <= 0 || layout.tubeHeightPx <= 0.0f) {
        return g;
    }

    const int n = layout.digitCount;
    const float minX = layout.rects[0].x0;
    const float maxX = layout.rects[n - 1].x1;
    const float minY = layout.rects[0].y0;
    const float maxY = layout.rects[0].y1;

    const float displayW = std::max(1.0f, maxX - minX);
    const float displayH = std::max(1.0f, maxY - minY);

    g.valid = true;
    g.cx = 0.5f * (minX + maxX);
    g.cy = 0.5f * (minY + maxY) + params.windowYOffset * displayH;

    // Frame the full Nixie tube height with a clean 3% breathing margin per edge at Window Height = 1.0
    const float winHeightScale = std::max(0.05f, params.windowHeight);
    const float baseWinH = displayH * 1.06f;
    g.winH = std::max(4.0f, baseWinH * winHeightScale);
    g.winW = std::max(4.0f, displayW + displayH * 0.06f + params.windowWidthPad * displayH);

    // Anchor bezel thickness scale to tube height (baseWinH) so narrowing Window Height to crop
    // tube pins/domes keeps flanges, bevels, and corner screws solid and proportional.
    const float fScale = std::max(0.1f, params.frameScale);
    g.scaleRef = (baseWinH / 0.45f) * fScale;

    g.padTopPx    = std::max(1.0f, params.padTop    * g.scaleRef);
    g.padBottomPx = std::max(1.0f, params.padBottom * g.scaleRef);
    g.padLeftPx   = std::max(1.0f, params.padLeft   * g.scaleRef);
    g.padRightPx  = std::max(1.0f, params.padRight  * g.scaleRef);

    g.outerW  = g.winW + g.padLeftPx + g.padRightPx;
    g.outerH  = g.winH + g.padTopPx + g.padBottomPx;
    // OpenFX is bottom-up (+Y is up): larger Top Flange shifts outerCy up, larger Right Flange shifts outerCx right
    g.outerCx = g.cx + 0.5f * (g.padRightPx - g.padLeftPx);
    g.outerCy = g.cy + 0.5f * (g.padTopPx - g.padBottomPx);

    const float cr = clampf(params.cornerRadius, 0.0f, 0.5f);
    const float minOuter = std::min(g.outerW, g.outerH);
    const float minWin   = std::min(g.winW, g.winH);
    g.outerR = std::min(0.5f * minOuter, cr * minOuter * 0.35f);
    g.winR   = std::min(0.5f * minWin, g.outerR * 0.25f);

    g.bevelPx       = std::max(0.5f, params.bevelWidth * g.scaleRef);
    g.screwDiamPx   = std::max(0.0f, params.screwSize * g.scaleRef);
    g.pointerSizePx = std::max(0.0f, params.pointerSize * g.scaleRef);

    // Corner-locked screws: always stay tight to outer corners regardless of flange expansion
    const float outerLeft   = g.outerCx - 0.5f * g.outerW;
    const float outerRight  = g.outerCx + 0.5f * g.outerW;
    const float outerBottom = g.outerCy - 0.5f * g.outerH;
    const float outerTop    = g.outerCy + 0.5f * g.outerH;

    const float idealIns = 1.45f * g.bevelPx + 0.68f * g.screwDiamPx;
    const float insL = std::min(idealIns, 0.54f * g.padLeftPx);
    const float insR = std::min(idealIns, 0.54f * g.padRightPx);
    const float insT = std::min(idealIns, 0.54f * g.padTopPx);
    const float insB = std::min(idealIns, 0.54f * g.padBottomPx);

    // 0=TL, 1=TR, 2=BL, 3=BR
    g.screwX[0] = outerLeft + insL;   g.screwY[0] = outerTop - insT;
    g.screwX[1] = outerRight - insR;  g.screwY[1] = outerTop - insT;
    g.screwX[2] = outerLeft + insL;   g.screwY[2] = outerBottom + insB;
    g.screwX[3] = outerRight - insR;  g.screwY[3] = outerBottom + insB;

    const float dsPad = 0.045f * g.scaleRef + 4.0f;
    g.boundHalfW = 0.5f * g.outerW + dsPad;
    g.boundHalfH = 0.5f * g.outerH + dsPad;

    // Frame Label anchor & cached CoreText rasterization
    float baseLabelX = g.cx;
    float baseLabelY = g.cy;
    switch (params.labelAnchor) {
        case LabelAnchor::TopFlange:
            baseLabelY = g.cy + 0.5f * g.winH + 0.5f * g.padTopPx;
            break;
        case LabelAnchor::BottomFlange:
            baseLabelY = g.cy - 0.5f * g.winH - 0.5f * g.padBottomPx;
            break;
        case LabelAnchor::LeftFlange:
            baseLabelX = g.cx - 0.5f * g.winW - 0.5f * g.padLeftPx;
            break;
        case LabelAnchor::RightFlange:
            baseLabelX = g.cx + 0.5f * g.winW + 0.5f * g.padRightPx;
            break;
        case LabelAnchor::FreeCenter:
        default:
            break;
    }
    g.labelCx = baseLabelX + params.labelOffsetX * g.scaleRef;
    g.labelCy = baseLabelY + params.labelOffsetY * g.scaleRef;
    g.labelSizePx = std::max(4.0f, params.labelSize * g.scaleRef);

    if (!params.labelText.empty()) {
        g.labelRaster = rasterizeFrameLabel(
            params.labelText,
            params.labelFontPreset,
            params.labelCustomFont,
            g.labelSizePx,
            params.labelTracking,
            params.labelAppearance,
            g.scaleRef);
        if (g.labelRaster && g.labelRaster->valid()) {
            g.labelOriginX = g.labelCx - g.labelRaster->centerX;
            g.labelOriginY = g.labelCy - g.labelRaster->centerY;
        }
    }

    return g;
}

float evaluateMetalFrameWindowMask(const MetalFrameGeometry& geom,
                                   float pxCenter,
                                   float pyCenter) {
    if (!geom.valid) return 1.0f;
    const float dWin = sdRoundedBox(pxCenter, pyCenter, geom.cx, geom.cy, geom.winW, geom.winH, geom.winR);
    return sdfMask(dWin, 0.75f);
}

MetalFrameSample evaluateMetalFramePixel(const MetalFrameGeometry& geom,
                                         const MetalFrameParams& params,
                                         float pxCenter,
                                         float pyCenter) {
    MetalFrameSample s;
    if (!geom.valid) return s;

    // Fast bounding-box rejection around (outerCx, outerCy)
    if (std::abs(pxCenter - geom.outerCx) > geom.boundHalfW ||
        std::abs(pyCenter - geom.outerCy) > geom.boundHalfH) {
        return s;
    }

    const float dWin   = sdRoundedBox(pxCenter, pyCenter, geom.cx, geom.cy, geom.winW, geom.winH, geom.winR);
    const float dOuter = sdRoundedBox(pxCenter, pyCenter, geom.outerCx, geom.outerCy, geom.outerW, geom.outerH, geom.outerR);

    s.winMask = sdfMask(dWin, 0.75f);
    const float outerMask = sdfMask(dOuter, 0.75f);
    const float bezelRingMask = clamp01(outerMask - s.winMask);
    const float bezelOpacity = clamp01(params.bezelOpacity);

    // Backing cavity extends 1.5 px under the opaque bezel inner edge to prevent any anti-aliasing hairline seam
    const float cavMask = sdfMask(dWin - 1.5f * bezelOpacity, 0.75f);
    s.cavityAlpha = clamp01(params.cavityOpacity) * cavMask;

    // Inner rim overhang shadow cast into window interior
    if (s.winMask > 1e-4f && params.innerShadow > 1e-4f) {
        const float isCx = geom.cx + geom.bevelPx * 0.45f;
        const float isCy = geom.cy - geom.bevelPx * 0.75f;
        const float dIS = sdRoundedBox(pxCenter, pyCenter, isCx, isCy, geom.winW, geom.winH, geom.winR);
        const float isMask = 1.0f - sdfMask(dIS, geom.bevelPx * 1.1f);
        s.innerShadowFactor = 1.0f - clamp01(params.innerShadow) * isMask * s.winMask;
    }

    // Subtle recessed window glass glare (diagonal studio softbox reflection + thin top-lip edge glint)
    if (s.winMask > 1e-4f && params.glassGlare > 1e-4f) {
        const float wx = (pxCenter - geom.cx) / std::max(1.0f, geom.winW);
        const float wy = (pyCenter - geom.cy) / std::max(1.0f, geom.winH);
        const float diag = wx * 0.56f + wy * 0.83f;
        const float band1 = smoothstepf(0.02f, 0.22f, diag) * (1.0f - smoothstepf(0.28f, 0.52f, diag));
        const float band2 = 0.45f * smoothstepf(-0.24f, -0.10f, diag) * (1.0f - smoothstepf(-0.04f, 0.08f, diag));
        const float topFade = smoothstepf(-0.48f, 0.45f, wy);
        const float topLip = 0.55f * smoothstepf(0.42f, 0.495f, wy) * (1.0f - smoothstepf(0.495f, 0.505f, wy));
        const float pattern = clamp01((band1 + band2) * (0.28f + 0.72f * topFade) + topLip);
        s.glassGlareAlpha = clamp01(pattern * clamp01(params.glassGlare) * 0.085f) * s.winMask;
        s.glassGlareRgb = {0.86f, 0.90f, 0.96f};
    }

    // Optional red side alignment pointers (45-deg rotated squares clipped inside window)
    if (params.showPointers && s.winMask > 1e-4f && geom.pointerSizePx > 0.5f) {
        constexpr float kCos45 = 0.70710678f;
        const float halfP = 0.5f * geom.pointerSizePx;
        const float dL = sdRotatedBox(pxCenter, pyCenter, geom.cx - 0.5f * geom.winW, geom.cy, halfP, halfP, kCos45, kCos45);
        const float dR = sdRotatedBox(pxCenter, pyCenter, geom.cx + 0.5f * geom.winW, geom.cy, halfP, halfP, kCos45, kCos45);
        const float pMask = std::max(sdfMask(dL, 0.75f), sdfMask(dR, 0.75f)) * s.winMask;
        s.pointerAlpha = pMask;
        s.pointerRgb = {0.72f, 0.14f, 0.06f};
    }

    // Outer drop shadow (cast behind bezel onto footage / transparent alpha)
    if (params.outerShadow > 1e-4f && outerMask < 1.0f - 1e-4f) {
        const float dsCx = geom.outerCx + 0.008f * geom.scaleRef;
        const float dsCy = geom.outerCy - 0.012f * geom.scaleRef;
        const float dsSoft = std::max(1.0f, 0.022f * geom.scaleRef);
        const float dDS = sdRoundedBox(pxCenter, pyCenter, dsCx, dsCy, geom.outerW, geom.outerH, geom.outerR);
        const float dsFull = sdfMask(dDS, dsSoft);
        const float dsCutout = sdfMask(dOuter + 1.5f * bezelOpacity, 0.75f);
        const float dsMask = clamp01(dsFull - dsCutout);
        s.dropShadowAlpha = dsMask * clamp01(params.outerShadow);
    }

    // 2.5D Heightmap -> Normal Map -> Split-Sum Studio IBL PBR Bezel
    s.bezelAlpha = bezelRingMask * bezelOpacity;
    if (s.bezelAlpha > 1e-4f) {
        const BezelHeightSample hc = evalBezelHeight(geom, params, pxCenter, pyCenter);
        const BezelHeightSample hl = evalBezelHeight(geom, params, pxCenter - 1.0f, pyCenter);
        const BezelHeightSample hr = evalBezelHeight(geom, params, pxCenter + 1.0f, pyCenter);
        const BezelHeightSample hd = evalBezelHeight(geom, params, pxCenter, pyCenter - 1.0f);
        const BezelHeightSample hu = evalBezelHeight(geom, params, pxCenter, pyCenter + 1.0f);

        const float outerChamferW = std::max(1.25f, 1.25f * geom.bevelPx);
        const float innerChamferW = std::max(1.0f,  1.00f * geom.bevelPx);

        const float gx = 0.5f * (hr.h - hl.h);
        const float gy = 0.5f * (hu.h - hd.h);
        const float nx0 = -gx * outerChamferW;
        const float ny0 = -gy * outerChamferW;
        const float nz0 = 1.0f;
        const float invN = 1.0f / std::sqrt(nx0 * nx0 + ny0 * ny0 + nz0 * nz0);
        const float nx = nx0 * invN;
        const float ny = ny0 * invN;
        const float nz = nz0 * invN;

        // Reflection vector for camera view V = (0, 0, 1)
        const float rx = 2.0f * nz * nx;
        const float ry = 2.0f * nz * ny;

        // Pre-filtered studio softbox IBL (rough for cast iron, satin for steel/wear/glossy enamel)
        const Float3 envRough = sampleStudioEnv(rx, ry, 0.46f);
        const Float3 envSatin = sampleStudioEnv(rx, ry, 0.16f);

        // Direct top-left key & bottom-right cool kicker diffuse
        constexpr float kKeyX = -0.4782f, kKeyY = 0.5778f, kKeyZ = 0.6575f;
        constexpr float kRimX =  0.5504f, kRimY = -0.5204f, kRimZ = 0.6505f;
        const float ndotlKey = nx * kKeyX + ny * kKeyY + nz * kKeyZ;
        const float ndotlRim = std::max(0.0f, nx * kRimX + ny * kRimY + nz * kRimZ);
        const float diffKey  = clamp01((ndotlKey + 0.18f) / 1.18f);

        const float hi = clamp01(params.bevelHighlight);
        const float sh = clamp01(params.bevelShadow);
        const float fresnel = std::pow(clamp01(1.0f - nz), 4.0f);

        // Diffuse irradiance calibrated so flat metal preserves params.metalColor accurately
        const float ambTerm = 0.16f + 0.34f * (1.0f - sh);
        const float difTerm = (0.86f * diffKey + 0.16f * ndotlRim) * (0.35f + 0.78f * sh);
        const float totalDiff = ambTerm + difTerm;

        // 1. Cast-iron wrinkle-enamel base albedo (with subtle pore micro-darkening)
        const float poreTone = 1.0f + hc.microNoise * (0.16f * clamp01(params.crinkleAmount));
        Float3 albedo{
            clamp01(params.metalColorR * poreTone),
            clamp01(params.metalColorG * poreTone),
            clamp01(params.metalColorB * poreTone),
        };

        // 2. Convex-ridge bare-metal edge wear (organic breakup along chamfer shoulders + embossed tops)
        float wearMix = 0.0f;
        if (params.edgeWear > 1e-4f) {
            const float invScale = 1.0f / std::max(1.0f, geom.scaleRef);
            const float u = (pxCenter - geom.outerCx) * invScale;
            const float v = (pyCenter - geom.outerCy) * invScale;
            const float dOutRidge = std::abs(dOuter + outerChamferW * 0.90f);
            const float dInRidge  = std::abs(dWin   - innerChamferW * 0.90f);
            const float ridgeOut = 1.0f - smoothstepf(0.0f, std::max(1.8f, outerChamferW * 0.22f), dOutRidge);
            const float ridgeIn  = 1.0f - smoothstepf(0.0f, std::max(1.6f, innerChamferW * 0.24f), dInRidge);
            const float ridge = std::max(ridgeOut, ridgeIn);
            if (ridge > 1e-4f) {
                const float n1 = valueNoise2D(u * 68.0f + 11.3f, v * 68.0f - 7.1f);
                const float n2 = valueNoise2D(u * 190.0f + 3.7f, v * 190.0f + 29.1f);
                const float breakup = clamp01(0.22f + 0.78f * n1 * (0.45f + 0.55f * n2));
                wearMix = clamp01(ridge * breakup * clamp01(params.edgeWear) * 1.45f) * (1.0f - hc.headMask);
            }
            if (params.labelAppearance == LabelAppearance::EmbossedRaised && hc.labelCov > 1e-4f) {
                const float embWear = hc.labelCov * clamp01(params.edgeWear) * 0.45f * hc.flatMask;
                wearMix = std::max(wearMix, embWear);
            }
        }

        // Blend material properties across Cast Iron / Worn Bare Steel / Machined Screw Steel / Label Enamel
        float specRoughW = (0.22f + 0.14f * fresnel) * hi;
        float specSatinW = 0.0f;
        float metallicTint = 0.15f;

        // Bare-metal worn edges
        if (wearMix > 1e-4f) {
            const Float3 wornSteel{0.70f, 0.72f, 0.76f};
            albedo = mix3(albedo, wornSteel, wearMix);
            specRoughW = mixf(specRoughW, 0.08f * hi, wearMix);
            specSatinW = std::max(specSatinW, (0.48f + 0.20f * fresnel) * hi * wearMix);
            metallicTint = mixf(metallicTint, 0.80f, wearMix);
        }

        // Machined gunsteel corner screws
        if (hc.headMask > 1e-4f) {
            const Float3 screwSteel{0.44f, 0.46f, 0.50f};
            albedo = mix3(albedo, screwSteel, hc.headMask);
            specRoughW = mixf(specRoughW, 0.05f * hi, hc.headMask);
            specSatinW = mixf(specSatinW, (0.36f + 0.16f * fresnel) * hi, hc.headMask);
            metallicTint = mixf(metallicTint, 0.85f, hc.headMask);
        }

        // Label paint / enamel infill or thick raised enamel
        if (hc.labelCov > 1e-4f && hc.flatMask > 1e-4f) {
            const Float3 lblCol{clamp01(params.labelColorR), clamp01(params.labelColorG), clamp01(params.labelColorB)};
            if (params.labelAppearance == LabelAppearance::EngravedPaintFill) {
                const float pA = hc.labelCov * 0.88f * hc.flatMask;
                albedo = mix3(albedo, lblCol, pA);
                specRoughW = mixf(specRoughW, 0.12f * hi, pA);
                specSatinW = mixf(specSatinW, 0.14f * hi, pA);
                metallicTint = mixf(metallicTint, 0.05f, pA);
            } else if (params.labelAppearance == LabelAppearance::PaintedThickEnamel) {
                const float pA = hc.labelCov * 0.94f * hc.flatMask;
                albedo = mix3(albedo, lblCol, pA);
                specRoughW = mixf(specRoughW, 0.06f * hi, pA);
                specSatinW = mixf(specSatinW, (0.34f + 0.16f * fresnel) * hi, pA);
                metallicTint = mixf(metallicTint, 0.04f, pA);
            }
        }

        // Specular tint (dielectric white vs metallic albedo-tinted reflection)
        const Float3 specTint{
            mixf(1.0f, clampf(albedo.r * 1.35f, 0.35f, 1.0f), metallicTint),
            mixf(1.0f, clampf(albedo.g * 1.35f, 0.35f, 1.0f), metallicTint),
            mixf(1.0f, clampf(albedo.b * 1.35f, 0.35f, 1.0f), metallicTint),
        };

        Float3 col{
            albedo.r * totalDiff + (envRough.r * specRoughW + envSatin.r * specSatinW) * specTint.r,
            albedo.g * totalDiff + (envRough.g * specRoughW + envSatin.g * specSatinW) * specTint.g,
            albedo.b * totalDiff + (envRough.b * specRoughW + envSatin.b * specSatinW) * specTint.b,
        };

        // 3. Tight crevice Ambient Occlusion (inner lip, countersink ring, screw slots, engraved labels)
        const float inLipAO = (1.0f - smoothstepf(0.0f, innerChamferW * 0.65f, std::max(0.0f, dWin))) * 0.42f * sh;
        const float csAO    = hc.csRingMask * 0.62f * sh;
        const float slotAO  = hc.slotMask * 0.84f * sh;
        float lblAO = 0.0f;
        if (hc.labelCov > 1e-4f && hc.flatMask > 1e-4f) {
            const float dClamped = clamp01(params.labelDepth);
            if (params.labelAppearance == LabelAppearance::EngravedStamped) {
                lblAO = hc.labelCov * 0.44f * dClamped * hc.flatMask;
            } else if (params.labelAppearance == LabelAppearance::EngravedPaintFill) {
                lblAO = hc.labelCov * 0.14f * dClamped * hc.flatMask;
            }
        }
        const float ao = clamp01(1.0f - std::min(0.90f, inLipAO + csAO + slotAO + lblAO));
        auto softHighlightRolloff = [](float x) -> float {
            if (x <= 0.78f) return std::max(0.0f, x);
            const float over = x - 0.78f;
            return 0.78f + 0.22f * (over / (over + 0.32f));
        };
        col.r = softHighlightRolloff(col.r * ao);
        col.g = softHighlightRolloff(col.g * ao);
        col.b = softHighlightRolloff(col.b * ao);

        s.bezelRgb = col;
    }

    return s;
}

Float4 compositeMetalFramePixel(Float4 tubeLinearRec709,
                                Float3 glowLinearRec709,
                                Float4 bgEncoded,
                                bool compositeOverBg,
                                OutputColorSpace cs,
                                const MetalFrameSample& fs) {
    const float tubeAlpha = clamp01(tubeLinearRec709.a);
    const bool hasTube = tubeAlpha > 0.0f ||
                         tubeLinearRec709.r > 0.0f ||
                         tubeLinearRec709.g > 0.0f ||
                         tubeLinearRec709.b > 0.0f;
    const bool hasGlow = glowLinearRec709.r > 1e-6f ||
                         glowLinearRec709.g > 1e-6f ||
                         glowLinearRec709.b > 1e-6f;
    const bool hasFrame = fs.cavityAlpha > 1e-5f ||
                          fs.glassGlareAlpha > 1e-5f ||
                          fs.pointerAlpha > 1e-5f ||
                          fs.bezelAlpha > 1e-5f ||
                          fs.dropShadowAlpha > 1e-5f;

    if (!hasTube && !hasGlow && !hasFrame) {
        return compositeOverBg ? bgEncoded : Float4{0.0f, 0.0f, 0.0f, 0.0f};
    }

    Float3 fgLin{0.0f, 0.0f, 0.0f};
    float fgA = 0.0f;

    // 1. Outer drop shadow
    if (fs.dropShadowAlpha > 1e-5f) {
        const Float3 dsLin = displayRgbToWorkingLinear({0.02f, 0.02f, 0.025f}, cs);
        fgLin = {dsLin.r * fs.dropShadowAlpha, dsLin.g * fs.dropShadowAlpha, dsLin.b * fs.dropShadowAlpha};
        fgA = fs.dropShadowAlpha;
    }

    // 2. Window interior: Tubes Over recessed backing cavity, darkened by inner rim overhang, plus linear bloom
    if (hasTube || fs.cavityAlpha > 1e-5f || (hasGlow && fs.winMask > 1e-5f)) {
        const float sh = fs.innerShadowFactor;
        const Float3 cavLin709 = decodeTransfer({0.012f, 0.013f, 0.015f}, OutputColorSpace::Rec709Gamma24);
        const float cA = fs.cavityAlpha;
        const float tA = tubeAlpha;
        const float invTA = 1.0f - tA;

        const Float3 winRgb709{
            std::max(0.0f, tubeLinearRec709.r) * sh + cavLin709.r * (cA * sh) * invTA +
                std::max(0.0f, glowLinearRec709.r) * fs.winMask,
            std::max(0.0f, tubeLinearRec709.g) * sh + cavLin709.g * (cA * sh) * invTA +
                std::max(0.0f, glowLinearRec709.g) * fs.winMask,
            std::max(0.0f, tubeLinearRec709.b) * sh + cavLin709.b * (cA * sh) * invTA +
                std::max(0.0f, glowLinearRec709.b) * fs.winMask,
        };
        const float winA = clamp01(tA + cA * invTA);
        const Float3 winWork = linear709ToWorking(winRgb709, cs);

        const float invWinA = 1.0f - winA;
        fgLin.r = winWork.r + fgLin.r * invWinA;
        fgLin.g = winWork.g + fgLin.g * invWinA;
        fgLin.b = winWork.b + fgLin.b * invWinA;
        fgA = clamp01(winA + fgA * invWinA);
    }

    // 2b. Subtle recessed window glass reflection (sits behind the bezel lip, over tubes & cavity)
    if (fs.glassGlareAlpha > 1e-5f) {
        const Float3 glareLin = displayRgbToWorkingLinear(fs.glassGlareRgb, cs);
        const float gA = fs.glassGlareAlpha;
        fgLin.r += glareLin.r * gA;
        fgLin.g += glareLin.g * gA;
        fgLin.b += glareLin.b * gA;
        fgA = clamp01(fgA + gA * (1.0f - fgA));
    }

    // 3. Optional red alignment index pointers inside the window
    if (fs.pointerAlpha > 1e-5f) {
        const Float3 ptrLin = displayRgbToWorkingLinear(fs.pointerRgb, cs);
        const float pA = fs.pointerAlpha;
        const float invPA = 1.0f - pA;
        fgLin.r = ptrLin.r * pA + fgLin.r * invPA;
        fgLin.g = ptrLin.g * pA + fgLin.g * invPA;
        fgLin.b = ptrLin.b * pA + fgLin.b * invPA;
        fgA = clamp01(pA + fgA * invPA);
    }

    // 4. 2.5D PBR Cast-metal bezel (wrinkle-enamel normals, chamfers, edge wear, corner screws, label)
    if (fs.bezelAlpha > 1e-5f) {
        const Float3 bezLin = displayRgbToWorkingLinear(fs.bezelRgb, cs);
        const float bA = fs.bezelAlpha;
        const float invBA = 1.0f - bA;
        fgLin.r = bezLin.r * bA + fgLin.r * invBA;
        fgLin.g = bezLin.g * bA + fgLin.g * invBA;
        fgLin.b = bezLin.b * bA + fgLin.b * invBA;
        fgA = clamp01(bA + fgA * invBA);
    }

    // 5. Subtle warm neon bloom spill across the inner bezel rim and outside the window
    const float outsideWin = 1.0f - fs.winMask;
    const bool hasOuterGlow = hasGlow && (outsideWin > 1e-5f);
    if (hasOuterGlow) {
        const float spill = 0.55f * outsideWin;
        const Float3 outerGlow709{
            std::max(0.0f, glowLinearRec709.r) * spill,
            std::max(0.0f, glowLinearRec709.g) * spill,
            std::max(0.0f, glowLinearRec709.b) * spill,
        };
        const Float3 outerGlowWork = linear709ToWorking(outerGlow709, cs);
        fgLin.r += outerGlowWork.r;
        fgLin.g += outerGlowWork.g;
        fgLin.b += outerGlowWork.b;
    }

    if (compositeOverBg) {
        const Float3 bgLin = decodeTransfer({bgEncoded.r, bgEncoded.g, bgEncoded.b}, cs);
        const float invFgA = 1.0f - fgA;
        const Float3 compLin{
            fgLin.r + bgLin.r * invFgA,
            fgLin.g + bgLin.g * invFgA,
            fgLin.b + bgLin.b * invFgA,
        };
        const Float3 outEnc = encodeTransfer(compLin, cs);
        const float outA = clamp01(fgA + bgEncoded.a * invFgA);
        return {outEnc.r, outEnc.g, outEnc.b, outA};
    }

    const Float3 outEnc = encodeTransfer(fgLin, cs);
    float outA = fgA;
    if (hasOuterGlow && isDisplayReferred(cs)) {
        const float glowLuma = std::max({outEnc.r, outEnc.g, outEnc.b});
        outA = std::max(outA, clamp01(glowLuma));
    }
    return {outEnc.r, outEnc.g, outEnc.b, outA};
}

} // namespace nixie
