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

inline float sdCircle(float px, float py, float cx, float cy, float radius) {
    const float dx = px - cx;
    const float dy = py - cy;
    return std::sqrt(dx * dx + dy * dy) - radius;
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
    const float ux = tx * tx * (3.0f - 2.0f * tx);
    const float uy = ty * ty * (3.0f - 2.0f * ty);

    constexpr float invMax = 1.0f / 4294967295.0f;
    const float v00 = static_cast<float>(hash2i(ix, iy)) * invMax;
    const float v10 = static_cast<float>(hash2i(ix + 1, iy)) * invMax;
    const float v01 = static_cast<float>(hash2i(ix, iy + 1)) * invMax;
    const float v11 = static_cast<float>(hash2i(ix + 1, iy + 1)) * invMax;

    const float a = v00 + (v10 - v00) * ux;
    const float b = v01 + (v11 - v01) * ux;
    return a + (b - a) * uy;
}

inline float fbmCrinkle(float u, float v) {
    float sum = 0.0f;
    float amp = 0.5f;
    float freq = 140.0f;
    float norm = 0.0f;
    for (int oct = 0; oct < 5; ++oct) {
        sum += amp * valueNoise2D(u * freq + 17.3f * static_cast<float>(oct),
                                  v * freq + 31.7f * static_cast<float>(oct));
        norm += amp;
        freq *= 2.03f;
        amp *= 0.5f;
    }
    return sum / norm;
}

inline float blendOverlayScalar(float bg, float fg) {
    return (bg < 0.5f) ? (2.0f * bg * fg) : (1.0f - 2.0f * (1.0f - bg) * (1.0f - fg));
}

inline Float3 blendNormal(Float3 bg, Float3 fg, float alpha) {
    const float a = clamp01(alpha);
    return {
        bg.r + (fg.r - bg.r) * a,
        bg.g + (fg.g - bg.g) * a,
        bg.b + (fg.b - bg.b) * a,
    };
}

inline Float3 blendScreen(Float3 bg, Float3 fg, float alpha) {
    const float a = clamp01(alpha);
    const Float3 scr{
        1.0f - (1.0f - bg.r) * (1.0f - fg.r),
        1.0f - (1.0f - bg.g) * (1.0f - fg.g),
        1.0f - (1.0f - bg.b) * (1.0f - fg.b),
    };
    return blendNormal(bg, scr, a);
}

inline Float3 blendOverlay(Float3 bg, Float3 fg, float alpha) {
    const float a = clamp01(alpha);
    const Float3 ov{
        blendOverlayScalar(bg.r, fg.r),
        blendOverlayScalar(bg.g, fg.g),
        blendOverlayScalar(bg.b, fg.b),
    };
    return blendNormal(bg, ov, a);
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

    g.padXPx        = std::max(1.0f, params.padX * g.scaleRef);
    g.padYPx        = std::max(1.0f, params.padY * g.scaleRef);
    g.outerW        = g.winW + 2.0f * g.padXPx;
    g.outerH        = g.winH + 2.0f * g.padYPx;

    const float cr  = clampf(params.cornerRadius, 0.0f, 0.5f);
    const float minOuter = std::min(g.outerW, g.outerH);
    const float minWin   = std::min(g.winW, g.winH);
    g.outerR        = std::min(0.5f * minOuter, cr * minOuter * 0.35f);
    g.winR          = std::min(0.5f * minWin, g.outerR * 0.25f);

    g.bevelPx       = std::max(0.5f, params.bevelWidth * g.scaleRef);
    g.screwDiamPx   = std::max(0.0f, params.screwSize * g.scaleRef);
    g.pointerSizePx = std::max(0.0f, params.pointerSize * g.scaleRef);

    const float dsPad = 0.045f * g.scaleRef + 4.0f;
    g.boundHalfW    = 0.5f * g.outerW + dsPad;
    g.boundHalfH    = 0.5f * g.outerH + dsPad;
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

    // Fast bounding-box rejection for pixels outside the frame + outer drop shadow
    if (std::abs(pxCenter - geom.cx) > geom.boundHalfW ||
        std::abs(pyCenter - geom.cy) > geom.boundHalfH) {
        return s;
    }

    const float dWin = sdRoundedBox(pxCenter, pyCenter, geom.cx, geom.cy, geom.winW, geom.winH, geom.winR);
    const float dOuter = sdRoundedBox(pxCenter, pyCenter, geom.cx, geom.cy, geom.outerW, geom.outerH, geom.outerR);

    s.winMask = sdfMask(dWin, 0.75f);
    const float outerMask = sdfMask(dOuter, 0.75f);
    const float bezelRingMask = clamp01(outerMask - s.winMask);
    const float bezelOpacity = clamp01(params.bezelOpacity);

    // Backing cavity extends 1.5 px under the opaque bezel inner edge to prevent any anti-aliasing hairline seam
    const float cavMask = sdfMask(dWin - 1.5f * bezelOpacity, 0.75f);
    s.cavityAlpha = clamp01(params.cavityOpacity) * cavMask;

    // Inner rim shadow (top-left bevel overhang cast into window interior)
    if (s.winMask > 1e-4f && params.innerShadow > 1e-4f) {
        const float isCx = geom.cx + geom.bevelPx * 0.45f;
        const float isCy = geom.cy - geom.bevelPx * 0.75f;
        const float dIS = sdRoundedBox(pxCenter, pyCenter, isCx, isCy, geom.winW, geom.winH, geom.winR);
        const float isMask = 1.0f - sdfMask(dIS, geom.bevelPx * 1.1f);
        s.innerShadowFactor = 1.0f - clamp01(params.innerShadow) * isMask * s.winMask;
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
        const float dsCx = geom.cx + 0.008f * geom.scaleRef;
        const float dsCy = geom.cy - 0.012f * geom.scaleRef;
        const float dsSoft = std::max(1.0f, 0.022f * geom.scaleRef);
        const float dDS = sdRoundedBox(pxCenter, pyCenter, dsCx, dsCy, geom.outerW, geom.outerH, geom.outerR);
        const float dsFull = sdfMask(dDS, dsSoft);
        const float dsCutout = sdfMask(dOuter + 1.5f * bezelOpacity, 0.75f);
        const float dsMask = clamp01(dsFull - dsCutout);
        s.dropShadowAlpha = dsMask * clamp01(params.outerShadow);
    }

    // Cast-metal bezel ring shading (crinkle grain + outer/inner directional bevels + 4 slotted screws)
    s.bezelAlpha = bezelRingMask * bezelOpacity;
    if (s.bezelAlpha > 1e-4f) {
        const Float3 whiteBg{0.92f, 0.94f, 0.96f};
        const Float3 blackBg{0.02f, 0.02f, 0.025f};
        Float3 col{clamp01(params.metalColorR), clamp01(params.metalColorG), clamp01(params.metalColorB)};

        // 1. Hammertone crinkle noise (Overlay blend, locked to bezel coordinates)
        if (params.crinkleAmount > 1e-4f) {
            const float nu = (pxCenter - geom.cx) / std::max(1.0f, geom.scaleRef);
            const float nv = (pyCenter - geom.cy) / std::max(1.0f, geom.scaleRef);
            const float nVal = fbmCrinkle(nu, nv);
            const float shaped = clampf(0.5f + (nVal - 0.5f) * 1.25f * 0.64f, 0.34f, 0.66f);
            col = blendOverlay(col, {shaped, shaped, shaped}, clamp01(params.crinkleAmount));
        }

        // 2. Outer chamfer highlight (top-left) & shadow (bottom-right)
        const float dOutHiSub = sdRoundedBox(pxCenter, pyCenter,
                                             geom.cx + geom.bevelPx * 0.72f,
                                             geom.cy - geom.bevelPx * 0.85f,
                                             geom.outerW, geom.outerH, geom.outerR);
        const float outHiMask = clamp01(outerMask - sdfMask(dOutHiSub, geom.bevelPx * 0.26f));
        col = blendScreen(col, whiteBg, outHiMask * clamp01(params.bevelHighlight) * 0.65f);

        const float dOutShSub = sdRoundedBox(pxCenter, pyCenter,
                                             geom.cx - geom.bevelPx * 0.78f,
                                             geom.cy + geom.bevelPx * 0.92f,
                                             geom.outerW, geom.outerH, geom.outerR);
        const float outShMask = clamp01(outerMask - sdfMask(dOutShSub, geom.bevelPx * 0.32f));
        col = blendNormal(col, blackBg, outShMask * clamp01(params.bevelShadow) * 0.78f);

        // 3. Inner rim chamfer highlight (bottom-right) & shadow (top-left)
        const float inRimW = geom.winW + 2.0f * geom.bevelPx * 1.15f;
        const float inRimH = geom.winH + 2.0f * geom.bevelPx * 1.15f;
        const float inRimR = geom.outerR * 0.35f;
        const float inRimOuter = sdfMask(
            sdRoundedBox(pxCenter, pyCenter, geom.cx, geom.cy, inRimW, inRimH, inRimR),
            geom.bevelPx * 0.18f);

        const float inSubW = geom.winW + geom.bevelPx * 0.5f;
        const float inSubH = geom.winH + geom.bevelPx * 0.5f;
        const float inSubR = geom.outerR * 0.30f;

        const float dInHiSub = sdRoundedBox(pxCenter, pyCenter,
                                            geom.cx - geom.bevelPx * 0.65f,
                                            geom.cy + geom.bevelPx * 0.75f,
                                            inSubW, inSubH, inSubR);
        const float inHiMask = clamp01(inRimOuter - sdfMask(dInHiSub, geom.bevelPx * 0.25f));
        col = blendScreen(col, whiteBg, inHiMask * clamp01(params.bevelHighlight) * 0.80f);

        const float dInShSub = sdRoundedBox(pxCenter, pyCenter,
                                            geom.cx + geom.bevelPx * 0.65f,
                                            geom.cy - geom.bevelPx * 0.75f,
                                            inSubW, inSubH, inSubR);
        const float inShMask = clamp01(inRimOuter - sdfMask(dInShSub, geom.bevelPx * 0.25f));
        col = blendNormal(col, blackBg, inShMask * clamp01(params.bevelShadow) * 0.88f);

        // 4. Four circular slotted steel corner screws (TL, TR, BL, BR)
        if (params.showScrews && geom.screwDiamPx > 1.0f) {
            const float sxOff = 0.5f * geom.winW + 0.5f * geom.padXPx;
            const float syOff = 0.5f * geom.winH + 0.5f * geom.padYPx;
            const float R = 0.5f * geom.screwDiamPx;
            const float ringSoft = std::max(0.5f, geom.screwDiamPx * 0.09f);
            const float glintSoft = std::max(0.5f, geom.screwDiamPx * 0.14f);

            // Exact slot angles from Retro Rotary Counter.setting: TL 22, TR -34, BL 48, BR -15 deg
            const float scX[4]   = {geom.cx - sxOff, geom.cx + sxOff, geom.cx - sxOff, geom.cx + sxOff};
            const float scY[4]   = {geom.cy + syOff, geom.cy + syOff, geom.cy - syOff, geom.cy - syOff};
            const float cosA[4]  = {0.92718385f,  0.82903757f, 0.66913061f,  0.96592583f};
            const float sinA[4]  = {0.37460659f, -0.55919290f, 0.74314483f, -0.25881905f};

            float ringMask  = 0.0f;
            float headMask  = 0.0f;
            float glintMask = 0.0f;
            float slotMask  = 0.0f;

            for (int i = 0; i < 4; ++i) {
                const float dRing = sdCircle(pxCenter, pyCenter,
                                             scX[i] + geom.screwDiamPx * 0.06f,
                                             scY[i] - geom.screwDiamPx * 0.06f,
                                             R * 1.24f);
                ringMask = std::max(ringMask, sdfMask(dRing, ringSoft));

                const float dHead = sdCircle(pxCenter, pyCenter, scX[i], scY[i], R);
                const float hM = sdfMask(dHead, 0.65f);
                headMask = std::max(headMask, hM);

                const float dGlint = sdCircle(pxCenter, pyCenter,
                                              scX[i] - geom.screwDiamPx * 0.14f,
                                              scY[i] + geom.screwDiamPx * 0.15f,
                                              R * 0.52f);
                glintMask = std::max(glintMask, sdfMask(dGlint, glintSoft) * hM);

                const float dSlot = sdRotatedBox(pxCenter, pyCenter, scX[i], scY[i],
                                                 geom.screwDiamPx * 0.52f,
                                                 geom.screwDiamPx * 0.065f,
                                                 cosA[i], sinA[i]);
                slotMask = std::max(slotMask, sdfMask(dSlot, 0.6f) * hM);
            }

            const Float3 steelBg{0.48f, 0.49f, 0.51f};
            col = blendNormal(col, blackBg, ringMask * 0.78f);
            col = blendNormal(col, steelBg, headMask);
            col = blendScreen(col, whiteBg, glintMask * 0.55f);
            col = blendNormal(col, blackBg, slotMask * 0.88f);
        }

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

    // 4. Cast-metal bezel (crinkle, bevels, corner screws)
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
