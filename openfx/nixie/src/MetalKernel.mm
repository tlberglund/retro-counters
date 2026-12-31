#import <Metal/Metal.h>

#include "MetalKernel.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

namespace nixie {

namespace {

struct MetalUniforms {
    int width;
    int height;
    int bloomWidth;
    int bloomHeight;
    int srcRowFloats;
    int dstRowFloats;
    int digitCount;
    int colorSpace;
    int compositeOverBg;
    int hasSrcBuf;
    int hasSeparators;
    int _padInt0;
    float filamentBrightness;
    float tubeAmbient;
    float glowGain;
    float _padFloat0;

    int frameEnabled;
    int frameShowScrews;
    int frameShowPointers;
    int frameHasLabel;
    int frameLabelAppearance;
    int frameLabelWidth;
    int frameLabelHeight;
    int _padFrameInt;

    float frameCx;
    float frameCy;
    float frameWinW;
    float frameWinH;
    float frameWinR;
    float frameOuterCx;
    float frameOuterCy;
    float frameOuterW;
    float frameOuterH;
    float frameOuterR;
    float frameScaleRef;
    float frameBevelPx;
    float frameScrewDiamPx;
    float framePointerSizePx;
    float frameScrewX[4];
    float frameScrewY[4];
    float frameBoundHalfW;
    float frameBoundHalfH;
    float frameMetalR;
    float frameMetalG;
    float frameMetalB;
    float frameBezelOpacity;
    float frameCrinkleAmount;
    float frameBevelHighlight;
    float frameBevelShadow;
    float frameEdgeWear;
    float frameGlassGlare;
    float frameCavityOpacity;
    float frameInnerShadow;
    float frameOuterShadow;
    float frameLabelOriginX;
    float frameLabelOriginY;
    float frameLabelDepth;
    float frameLabelColorR;
    float frameLabelColorG;
    float frameLabelColorB;

    int slotKinds[kMaxSlots];
    float rects[kMaxSlots * 4];            // x0, y0, x1, y1 per slot
    float weights[kMaxSlots * kNumDigits]; // 16 * 10 weights
};

static const char* kMetalShaderSource = R"METAL(
#include <metal_stdlib>
using namespace metal;

constant int kMaxSlots = 16;
constant int kNumDigits = 10;
constant float kBloomThreshold = 0.8f;

constant float kGaussianHalfKernel[9] = {
    1.0000000f / 9.6943736f,
    0.9692332f / 9.6943736f,
    0.8824969f / 9.6943736f,
    0.7548396f / 9.6943736f,
    0.6065307f / 9.6943736f,
    0.4578334f / 9.6943736f,
    0.3246525f / 9.6943736f,
    0.2162652f / 9.6943736f,
    0.1353353f / 9.6943736f
};

constant float kScrewCos[4] = {0.92718385f,  0.82903757f, 0.66913061f,  0.96592583f};
constant float kScrewSin[4] = {0.37460659f, -0.55919290f, 0.74314483f, -0.25881905f};

struct MetalUniforms {
    int width;
    int height;
    int bloomWidth;
    int bloomHeight;
    int srcRowFloats;
    int dstRowFloats;
    int digitCount;
    int colorSpace;
    int compositeOverBg;
    int hasSrcBuf;
    int hasSeparators;
    int _padInt0;
    float filamentBrightness;
    float tubeAmbient;
    float glowGain;
    float _padFloat0;

    int frameEnabled;
    int frameShowScrews;
    int frameShowPointers;
    int frameHasLabel;
    int frameLabelAppearance;
    int frameLabelWidth;
    int frameLabelHeight;
    int _padFrameInt;

    float frameCx;
    float frameCy;
    float frameWinW;
    float frameWinH;
    float frameWinR;
    float frameOuterCx;
    float frameOuterCy;
    float frameOuterW;
    float frameOuterH;
    float frameOuterR;
    float frameScaleRef;
    float frameBevelPx;
    float frameScrewDiamPx;
    float framePointerSizePx;
    float frameScrewX[4];
    float frameScrewY[4];
    float frameBoundHalfW;
    float frameBoundHalfH;
    float frameMetalR;
    float frameMetalG;
    float frameMetalB;
    float frameBezelOpacity;
    float frameCrinkleAmount;
    float frameBevelHighlight;
    float frameBevelShadow;
    float frameEdgeWear;
    float frameGlassGlare;
    float frameCavityOpacity;
    float frameInnerShadow;
    float frameOuterShadow;
    float frameLabelOriginX;
    float frameLabelOriginY;
    float frameLabelDepth;
    float frameLabelColorR;
    float frameLabelColorG;
    float frameLabelColorB;

    int slotKinds[kMaxSlots];
    float rects[kMaxSlots * 4];
    float weights[kMaxSlots * kNumDigits];
};

inline bool isDisplayReferred(int cs) {
    return cs == 0 || cs == 1;
}

inline float3 linearRec709ToDWG(float3 rgb) {
    return float3(
        0.5627675f * rgb.x + 0.3235166f * rgb.y + 0.1137160f * rgb.z,
        0.0777546f * rgb.x + 0.7495773f * rgb.y + 0.1726680f * rgb.z,
        0.0646692f * rgb.x + 0.1919987f * rgb.y + 0.7433321f * rgb.z
    );
}

inline float3 linearRec709ToAP1(float3 rgb) {
    return float3(
        0.6130974f * rgb.x + 0.3395231f * rgb.y + 0.0473795f * rgb.z,
        0.0701937f * rgb.x + 0.9163539f * rgb.y + 0.0134524f * rgb.z,
        0.0206156f * rgb.x + 0.1095698f * rgb.y + 0.8698146f * rgb.z
    );
}

inline float agxContrastPoly(float x) {
    float x2 = x * x;
    float x4 = x2 * x2;
    return 15.5f * x4 * x2
         - 40.14f * x4 * x
         + 31.96f * x4
         - 6.868f * x2 * x
         + 0.4298f * x2
         + 0.1191f * x
         - 0.00232f;
}

inline float3 agxToneMapLinear(float3 rgb) {
    float3 c0 = max(rgb, float3(0.0f));
    if (c0.x == 0.0f && c0.y == 0.0f && c0.z == 0.0f) {
        return float3(0.0f);
    }

    float r = 0.842479062253094f * c0.x + 0.0784335999999992f * c0.y + 0.0792237451477643f * c0.z;
    float g = 0.0423282422610123f * c0.x + 0.878468636469772f  * c0.y + 0.0791661274605434f * c0.z;
    float b = 0.0423756549057051f * c0.x + 0.0784336f          * c0.y + 0.879142973793104f  * c0.z;

    const float minEv = -12.47393f;
    const float maxEv = 4.026069f;
    const float invRange = 1.0f / (maxEv - minEv);

    r = clamp((log2(max(r, 1e-10f)) - minEv) * invRange, 0.0f, 1.0f);
    g = clamp((log2(max(g, 1e-10f)) - minEv) * invRange, 0.0f, 1.0f);
    b = clamp((log2(max(b, 1e-10f)) - minEv) * invRange, 0.0f, 1.0f);

    r = agxContrastPoly(r);
    g = agxContrastPoly(g);
    b = agxContrastPoly(b);

    float or_ = 1.19687900512017f   * r - 0.0980208811401368f * g - 0.0990297440797205f * b;
    float og_ = -0.0528968517574562f * r + 1.15190312990417f   * g - 0.0989611768448433f * b;
    float ob_ = -0.0529716355144438f * r - 0.0980434501171241f * g + 1.15107367264116f   * b;

    return float3(
        pow(clamp(or_, 0.0f, 1.0f), 2.2f),
        pow(clamp(og_, 0.0f, 1.0f), 2.2f),
        pow(clamp(ob_, 0.0f, 1.0f), 2.2f)
    );
}

inline float encodeRec709(float x) {
    return (x <= 0.0f) ? 0.0f : pow(x, 1.0f / 2.4f);
}
inline float decodeRec709(float x) {
    return (x <= 0.0f) ? 0.0f : pow(x, 2.4f);
}
inline float encodeSRGBScalar(float x) {
    if (x <= 0.0f) return 0.0f;
    if (x <= 0.0031308f) return 12.92f * x;
    return 1.055f * pow(x, 1.0f / 2.4f) - 0.055f;
}
inline float decodeSRGBScalar(float x) {
    if (x <= 0.0f) return 0.0f;
    if (x <= 0.04045f) return x / 12.92f;
    return pow((x + 0.055f) / 1.055f, 2.4f);
}
inline float encodeDI(float x) {
    if (x <= 0.00262409f) return x * 10.44426855f;
    return (log2(x + 0.0075f) + 7.0f) * 0.07329248f;
}
inline float decodeDI(float x) {
    if (x <= 0.02740668f) return x / 10.44426855f;
    return pow(2.0f, (x / 0.07329248f) - 7.0f) - 0.0075f;
}
inline float encodeACEScctScalar(float x) {
    if (x <= 0.0078125f) return 10.5402377416545f * x + 0.0729055341958355f;
    return (log2(x) + 9.72f) / 17.52f;
}
inline float decodeACEScctScalar(float x) {
    if (x <= 0.155251141552511f) return (x - 0.0729055341958355f) / 10.5402377416545f;
    return pow(2.0f, x * 17.52f - 9.72f);
}

inline float3 encodeTransfer(float3 lin, int cs) {
    if (cs == 0) {
        float3 c = clamp(lin, 0.0f, 1.0f);
        return float3(encodeRec709(c.x), encodeRec709(c.y), encodeRec709(c.z));
    } else if (cs == 1) {
        float3 c = clamp(lin, 0.0f, 1.0f);
        return float3(encodeSRGBScalar(c.x), encodeSRGBScalar(c.y), encodeSRGBScalar(c.z));
    } else if (cs == 3) {
        return float3(encodeDI(lin.x), encodeDI(lin.y), encodeDI(lin.z));
    } else if (cs == 5) {
        return float3(encodeACEScctScalar(lin.x), encodeACEScctScalar(lin.y), encodeACEScctScalar(lin.z));
    }
    return lin;
}

inline float3 decodeTransfer(float3 enc, int cs) {
    if (cs == 0) {
        return float3(decodeRec709(enc.x), decodeRec709(enc.y), decodeRec709(enc.z));
    } else if (cs == 1) {
        return float3(decodeSRGBScalar(enc.x), decodeSRGBScalar(enc.y), decodeSRGBScalar(enc.z));
    } else if (cs == 3) {
        return float3(decodeDI(enc.x), decodeDI(enc.y), decodeDI(enc.z));
    } else if (cs == 5) {
        return float3(decodeACEScctScalar(enc.x), decodeACEScctScalar(enc.y), decodeACEScctScalar(enc.z));
    }
    return enc;
}

inline float4 transformAndComposite(float4 tubeLinear, float3 glowLinear, float4 bgEnc, bool compositeOverBg, int cs) {
    float tubeAlpha = clamp(tubeLinear.w, 0.0f, 1.0f);
    bool hasTube = tubeAlpha > 0.0f || tubeLinear.x > 0.0f || tubeLinear.y > 0.0f || tubeLinear.z > 0.0f;
    bool hasGlow = glowLinear.x > 1e-6f || glowLinear.y > 1e-6f || glowLinear.z > 1e-6f;

    if (!hasTube && !hasGlow) {
        return compositeOverBg ? bgEnc : float4(0.0f);
    }

    float3 combined = max(tubeLinear.xyz, float3(0.0f)) + max(glowLinear, float3(0.0f));
    float3 fgWorking;
    if (isDisplayReferred(cs)) {
        fgWorking = agxToneMapLinear(combined);
    } else if (cs == 3) {
        fgWorking = linearRec709ToDWG(combined);
    } else if (cs == 4 || cs == 5) {
        fgWorking = linearRec709ToAP1(combined);
    } else {
        fgWorking = combined;
    }

    if (compositeOverBg) {
        float3 bgLin = decodeTransfer(bgEnc.xyz, cs);
        float invA = 1.0f - tubeAlpha;
        float3 compLin = fgWorking + bgLin * invA;
        float3 outEnc = encodeTransfer(compLin, cs);
        float outA = clamp(tubeAlpha + bgEnc.w * invA, 0.0f, 1.0f);
        return float4(outEnc, outA);
    }

    float3 outEnc = encodeTransfer(fgWorking, cs);
    float outA = tubeAlpha;
    if (hasGlow && isDisplayReferred(cs)) {
        float glowLuma = max(outEnc.x, max(outEnc.y, outEnc.z));
        outA = max(tubeAlpha, clamp(glowLuma, 0.0f, 1.0f));
    }
    return float4(outEnc, outA);
}

// ============================================================================
// 2.5D Heightmap -> Normal Map -> Studio IBL PBR Bezel (matched to MetalFrame.cpp)
// ============================================================================

inline float sdRoundedBox(float px, float py, float cx, float cy, float w, float h, float r) {
    float rr = max(0.0f, min(r, 0.5f * min(w, h)));
    float hx = max(0.0f, 0.5f * w - rr);
    float hy = max(0.0f, 0.5f * h - rr);
    float dx = fabs(px - cx) - hx;
    float dy = fabs(py - cy) - hy;
    float ox = max(dx, 0.0f);
    float oy = max(dy, 0.0f);
    return sqrt(ox * ox + oy * oy) + min(max(dx, dy), 0.0f) - rr;
}

inline float sdRotatedBox(float px, float py, float cx, float cy, float halfW, float halfH, float cosA, float sinA) {
    float dx = px - cx;
    float dy = py - cy;
    float rx = dx * cosA + dy * sinA;
    float ry = -dx * sinA + dy * cosA;
    float bx = fabs(rx) - halfW;
    float by = fabs(ry) - halfH;
    float ox = max(bx, 0.0f);
    float oy = max(by, 0.0f);
    return sqrt(ox * ox + oy * oy) + min(max(bx, by), 0.0f);
}

inline float sdfMask(float d, float softPx) {
    float e = max(0.5f, softPx);
    return 1.0f - smoothstep(-e, e, d);
}

inline float filletedChamfer(float t, float fillet) {
    float s = clamp(t, 0.0f, 1.0f);
    float f = clamp(fillet, 0.02f, 0.45f);
    float k = 1.0f / (1.0f - 0.5f * f);
    if (s <= 1.0f - f) {
        return k * s;
    }
    float u = (1.0f - s) / f;
    return 1.0f - 0.5f * k * f * u * u;
}

inline uint hash2i(int x, int y) {
    uint h = uint(x) * 374761393u + uint(y) * 668265263u;
    h = (h ^ (h >> 13u)) * 1274126177u;
    return h ^ (h >> 16u);
}

inline float valueNoise2D(float x, float y) {
    float fx = floor(x);
    float fy = floor(y);
    int ix = int(fx);
    int iy = int(fy);
    float tx = x - fx;
    float ty = y - fy;
    float ux = tx * tx * tx * (tx * (tx * 6.0f - 15.0f) + 10.0f);
    float uy = ty * ty * ty * (ty * (ty * 6.0f - 15.0f) + 10.0f);

    const float invMax = 1.0f / 4294967295.0f;
    float v00 = float(hash2i(ix, iy)) * invMax;
    float v10 = float(hash2i(ix + 1, iy)) * invMax;
    float v01 = float(hash2i(ix, iy + 1)) * invMax;
    float v11 = float(hash2i(ix + 1, iy + 1)) * invMax;

    float a = v00 + (v10 - v00) * ux;
    float b = v01 + (v11 - v01) * ux;
    return a + (b - a) * uy;
}

inline float evalWrinkleHeight(float u, float v, float scaleRef) {
    float coarse = 0.0f;
    float coarseNorm = 0.0f;
    {
        const float kCoarseFreq[2] = {28.0f, 57.0f};
        const float kCoarseAmp[2]  = {0.65f, 0.35f};
        const float kCosR[2]       = {0.96592583f, 0.73135370f};
        const float kSinR[2]       = {0.25881905f, 0.68199836f};
        for (int i = 0; i < 2; ++i) {
            float f = kCoarseFreq[i];
            float fade = smoothstep(1.6f, 3.4f, scaleRef / f);
            if (fade > 1e-4f) {
                float ru = u * kCosR[i] - v * kSinR[i];
                float rv = u * kSinR[i] + v * kCosR[i];
                float n = valueNoise2D(ru * f + 7.3f * float(i),
                                       rv * f + 19.1f * float(i));
                coarse += (n - 0.5f) * kCoarseAmp[i] * fade;
                coarseNorm += kCoarseAmp[i] * fade;
            }
        }
        if (coarseNorm > 1e-4f) coarse /= coarseNorm;
    }

    float fine = 0.0f;
    float fineNorm = 0.0f;
    {
        const float kFineFreq[3] = {165.0f, 335.0f, 680.0f};
        const float kFineAmp[3]  = {0.52f, 0.32f, 0.16f};
        const float kCosR[3]     = {0.92050485f, 0.79863551f, 0.32556815f};
        const float kSinR[3]     = {0.39073113f, 0.60181502f, 0.94551858f};
        for (int i = 0; i < 3; ++i) {
            float f = kFineFreq[i];
            float fade = smoothstep(1.6f, 3.4f, scaleRef / f);
            if (fade > 1e-4f) {
                float ru = u * kCosR[i] - v * kSinR[i];
                float rv = u * kSinR[i] + v * kCosR[i];
                float n = valueNoise2D(ru * f + 31.7f * float(i + 1),
                                       rv * f + 53.9f * float(i + 1));
                float dn = n - 0.5f;
                float ridged = 1.0f - 2.0f * sqrt(dn * dn + 0.008f);
                fine += (ridged - 0.44f) * kFineAmp[i] * fade;
                fineNorm += kFineAmp[i] * fade;
            }
        }
        if (fineNorm > 1e-4f) fine /= fineNorm;
    }

    return 0.18f * coarse + 0.82f * fine;
}

inline float2 fetchLabelTexel(texture2d<float, access::read> labelTex, int w, int h, int x, int y) {
    if (x < 0 || y < 0 || x >= w || y >= h) return float2(0.0f);
    return labelTex.read(uint2(x, y)).xy;
}

inline float2 sampleLabelRG(texture2d<float, access::read> labelTex,
                            constant MetalUniforms& u,
                            float lx,
                            float ly) {
    if (u.frameHasLabel == 0) return float2(0.0f);
    int w = u.frameLabelWidth;
    int h = u.frameLabelHeight;
    if (lx < -1.0f || ly < -1.0f || lx > float(w) + 1.0f || ly > float(h) + 1.0f) {
        return float2(0.0f);
    }
    float fx = lx - 0.5f;
    float fy = ly - 0.5f;
    float fxf = floor(fx);
    float fyf = floor(fy);
    float tx = fx - fxf;
    float ty = fy - fyf;
    int ix = int(fxf);
    int iy = int(fyf);

    float2 c00 = fetchLabelTexel(labelTex, w, h, ix,     iy);
    float2 c10 = fetchLabelTexel(labelTex, w, h, ix + 1, iy);
    float2 c01 = fetchLabelTexel(labelTex, w, h, ix,     iy + 1);
    float2 c11 = fetchLabelTexel(labelTex, w, h, ix + 1, iy + 1);

    float w00 = (1.0f - tx) * (1.0f - ty);
    float w10 = tx * (1.0f - ty);
    float w01 = (1.0f - tx) * ty;
    float w11 = tx * ty;
    return w00 * c00 + w10 * c10 + w01 * c01 + w11 * c11;
}

struct BezelHeightSampleGPU {
    float h;
    float hBase;
    float tOut;
    float tIn;
    float headMask;
    float csRingMask;
    float slotMask;
    float labelCov;
    float flatMask;
    float microNoise;
};

inline BezelHeightSampleGPU evalBezelHeight(constant MetalUniforms& u,
                                            texture2d<float, access::read> labelTex,
                                            float px,
                                            float py) {
    BezelHeightSampleGPU out;
    out.h = 0.0f;
    out.hBase = 0.0f;
    out.tOut = 0.0f;
    out.tIn = 0.0f;
    out.headMask = 0.0f;
    out.csRingMask = 0.0f;
    out.slotMask = 0.0f;
    out.labelCov = 0.0f;
    out.flatMask = 0.0f;
    out.microNoise = 0.0f;

    float dOuter = sdRoundedBox(px, py, u.frameOuterCx, u.frameOuterCy, u.frameOuterW, u.frameOuterH, u.frameOuterR);
    float dWin   = sdRoundedBox(px, py, u.frameCx, u.frameCy, u.frameWinW, u.frameWinH, u.frameWinR);

    float outerChamferW = max(1.25f, 1.25f * u.frameBevelPx);
    float innerChamferW = max(1.0f,  1.00f * u.frameBevelPx);
    out.tOut = clamp(-dOuter / outerChamferW, 0.0f, 1.0f);
    out.tIn  = clamp(dWin / innerChamferW, 0.0f, 1.0f);

    float filletOut = clamp(1.45f / outerChamferW, 0.08f, 0.28f);
    float filletIn  = clamp(1.35f / innerChamferW, 0.08f, 0.28f);
    float hOut = filletedChamfer(out.tOut, filletOut);
    float hIn  = filletedChamfer(out.tIn,  filletIn);
    out.hBase = min(hOut, hIn);

    float h = out.hBase;

    if (u.frameShowScrews != 0 && u.frameScrewDiamPx > 1.0f) {
        float R = 0.5f * u.frameScrewDiamPx;
        float csR = R * 1.18f;
        float cullR2 = (csR + 2.5f) * (csR + 2.5f);
        float slotWall = max(1.1f, R * 0.06f);

        for (int i = 0; i < 4; ++i) {
            float dx = px - u.frameScrewX[i];
            float dy = py - u.frameScrewY[i];
            float r2 = dx * dx + dy * dy;
            if (r2 > cullR2) continue;

            float r = sqrt(r2);
            float csWell = 1.0f - smoothstep(R * 0.98f, csR, r);
            h -= 0.34f * csWell;

            float csRing = smoothstep(R * 0.88f, R * 1.00f, r) * (1.0f - smoothstep(R * 1.03f, csR, r));
            out.csRingMask = max(out.csRingMask, csRing);

            if (r <= R + 1.5f) {
                float hM = sdfMask(r - R, 0.75f);
                if (hM > 1e-4f) {
                    float rn = clamp(r / max(1.0f, R), 0.0f, 1.0f);
                    float dome = pow(max(0.0f, 1.0f - rn * rn), 0.58f);
                    float hScrew = out.hBase - 0.32f + 0.68f * dome;

                    float dSlot = sdRotatedBox(px, py, u.frameScrewX[i], u.frameScrewY[i],
                                               R * 1.04f, R * 0.145f, kScrewCos[i], kScrewSin[i]);
                    float slotCarve = 1.0f - smoothstep(-slotWall, slotWall * 0.45f, dSlot);
                    hScrew -= 0.48f * slotCarve;

                    h = mix(h, hScrew, hM);
                    out.headMask = max(out.headMask, hM);
                    out.slotMask = max(out.slotMask, slotCarve * hM);
                }
            }
        }
    }

    out.flatMask = smoothstep(0.30f, 0.75f, out.hBase) * (1.0f - out.headMask);
    if (u.frameHasLabel != 0) {
        float2 rg = sampleLabelRG(labelTex, u, px - u.frameLabelOriginX, py - u.frameLabelOriginY);
        out.labelCov = rg.x;
        float bevH = rg.y;
        if (bevH > 1e-5f && out.flatMask > 1e-4f) {
            float d = clamp(u.frameLabelDepth, 0.0f, 3.0f);
            float hScale = -0.34f * d;
            if (u.frameLabelAppearance == 1) {
                hScale = -0.22f * d;
            } else if (u.frameLabelAppearance == 2) {
                hScale = +0.30f * d;
            } else if (u.frameLabelAppearance == 3) {
                hScale = +0.095f * d;
            }
            h += hScale * bevH * out.flatMask;
        }
    }

    if (u.frameCrinkleAmount > 1e-4f) {
        float invScale = 1.0f / max(1.0f, u.frameScaleRef);
        float nu = (px - u.frameOuterCx) * invScale;
        float nv = (py - u.frameOuterCy) * invScale;
        out.microNoise = evalWrinkleHeight(nu, nv, u.frameScaleRef);

        float supp = 1.0f - out.headMask;
        if (out.labelCov > 1e-4f) {
            float lblSupp = 0.55f;
            if (u.frameLabelAppearance == 2) {
                lblSupp = 0.15f;
            } else if (u.frameLabelAppearance == 3) {
                lblSupp = 0.74f;
            }
            supp *= (1.0f - lblSupp * out.labelCov);
        }
        h += out.microNoise * (0.14f * clamp(u.frameCrinkleAmount, 0.0f, 1.5f)) * supp;
    }

    out.h = h;
    return out;
}

inline float3 sampleStudioEnv(float rx, float ry, float softness) {
    float upGrad = clamp(ry * 0.5f + 0.5f, 0.0f, 1.0f);
    float3 env = float3(
        0.085f + 0.055f * upGrad,
        0.095f + 0.060f * upGrad,
        0.115f + 0.070f * upGrad
    );

    float d1 = sdRoundedBox(rx, ry, -0.48f,  0.52f, 0.68f, 0.52f, 0.12f);
    env += float3(1.48f, 1.44f, 1.38f) * (1.0f - smoothstep(-softness * 0.35f, softness, d1));

    float d2 = sdRoundedBox(rx, ry,  0.06f,  0.88f, 1.24f, 0.28f, 0.08f);
    env += float3(1.26f, 1.28f, 1.32f) * (1.0f - smoothstep(-softness * 0.35f, softness, d2));

    float d3 = sdRoundedBox(rx, ry, -0.88f, -0.05f, 0.36f, 1.04f, 0.08f);
    env += float3(0.68f, 0.71f, 0.76f) * (1.0f - smoothstep(-softness * 0.35f, softness, d3));

    float d4 = sdRoundedBox(rx, ry,  0.64f, -0.58f, 0.64f, 0.48f, 0.12f);
    env += float3(0.52f, 0.66f, 0.90f) * (1.0f - smoothstep(-softness * 0.35f, softness, d4));

    return env;
}

inline float3 displayRgbToWorkingLinear(float3 disp, int cs) {
    if (isDisplayReferred(cs)) {
        return decodeTransfer(disp, cs);
    }
    float3 lin709 = decodeTransfer(disp, 0);
    if (cs == 3) return linearRec709ToDWG(lin709);
    if (cs == 4 || cs == 5) return linearRec709ToAP1(lin709);
    return lin709;
}

inline float3 linear709ToWorking(float3 lin709, int cs) {
    if (isDisplayReferred(cs)) return agxToneMapLinear(lin709);
    if (cs == 3) return linearRec709ToDWG(lin709);
    if (cs == 4 || cs == 5) return linearRec709ToAP1(lin709);
    return lin709;
}

struct MetalFrameSampleGPU {
    float winMask;
    float innerShadowFactor;
    float cavityAlpha;
    float3 glassGlareRgb;
    float glassGlareAlpha;
    float3 pointerRgb;
    float pointerAlpha;
    float3 bezelRgb;
    float bezelAlpha;
    float dropShadowAlpha;
};

inline float evalWindowMask(constant MetalUniforms& u, float pxCenter, float pyCenter) {
    float dWin = sdRoundedBox(pxCenter, pyCenter, u.frameCx, u.frameCy, u.frameWinW, u.frameWinH, u.frameWinR);
    return sdfMask(dWin, 0.75f);
}

inline MetalFrameSampleGPU evalMetalFrame(constant MetalUniforms& u,
                                          texture2d<float, access::read> labelTex,
                                          float pxCenter,
                                          float pyCenter) {
    MetalFrameSampleGPU s;
    s.winMask = 0.0f;
    s.innerShadowFactor = 1.0f;
    s.cavityAlpha = 0.0f;
    s.glassGlareRgb = float3(0.0f);
    s.glassGlareAlpha = 0.0f;
    s.pointerRgb = float3(0.0f);
    s.pointerAlpha = 0.0f;
    s.bezelRgb = float3(0.0f);
    s.bezelAlpha = 0.0f;
    s.dropShadowAlpha = 0.0f;

    if (fabs(pxCenter - u.frameOuterCx) > u.frameBoundHalfW ||
        fabs(pyCenter - u.frameOuterCy) > u.frameBoundHalfH) {
        return s;
    }

    float dWin   = sdRoundedBox(pxCenter, pyCenter, u.frameCx, u.frameCy, u.frameWinW, u.frameWinH, u.frameWinR);
    float dOuter = sdRoundedBox(pxCenter, pyCenter, u.frameOuterCx, u.frameOuterCy, u.frameOuterW, u.frameOuterH, u.frameOuterR);

    s.winMask = sdfMask(dWin, 0.75f);
    float outerMask = sdfMask(dOuter, 0.75f);
    float bezelRingMask = clamp(outerMask - s.winMask, 0.0f, 1.0f);
    float bezelOpacity = clamp(u.frameBezelOpacity, 0.0f, 1.0f);

    float cavMask = sdfMask(dWin - 1.5f * bezelOpacity, 0.75f);
    s.cavityAlpha = clamp(u.frameCavityOpacity, 0.0f, 1.0f) * cavMask;

    if (s.winMask > 1e-4f && u.frameInnerShadow > 1e-4f) {
        float isCx = u.frameCx + u.frameBevelPx * 0.45f;
        float isCy = u.frameCy - u.frameBevelPx * 0.75f;
        float dIS = sdRoundedBox(pxCenter, pyCenter, isCx, isCy, u.frameWinW, u.frameWinH, u.frameWinR);
        float isMask = 1.0f - sdfMask(dIS, u.frameBevelPx * 1.1f);
        s.innerShadowFactor = 1.0f - clamp(u.frameInnerShadow, 0.0f, 1.0f) * isMask * s.winMask;
    }

    if (s.winMask > 1e-4f && u.frameGlassGlare > 1e-4f) {
        float wx = (pxCenter - u.frameCx) / max(1.0f, u.frameWinW);
        float wy = (pyCenter - u.frameCy) / max(1.0f, u.frameWinH);
        float diag = wx * 0.56f + wy * 0.83f;
        float band1 = smoothstep(0.02f, 0.22f, diag) * (1.0f - smoothstep(0.28f, 0.52f, diag));
        float band2 = 0.45f * smoothstep(-0.24f, -0.10f, diag) * (1.0f - smoothstep(-0.04f, 0.08f, diag));
        float topFade = smoothstep(-0.48f, 0.45f, wy);
        float topLip = 0.55f * smoothstep(0.42f, 0.495f, wy) * (1.0f - smoothstep(0.495f, 0.505f, wy));
        float pattern = clamp((band1 + band2) * (0.28f + 0.72f * topFade) + topLip, 0.0f, 1.0f);
        s.glassGlareAlpha = clamp(pattern * clamp(u.frameGlassGlare, 0.0f, 1.0f) * 0.085f, 0.0f, 1.0f) * s.winMask;
        s.glassGlareRgb = float3(0.86f, 0.90f, 0.96f);
    }

    if (u.frameShowPointers != 0 && s.winMask > 1e-4f && u.framePointerSizePx > 0.5f) {
        const float kCos45 = 0.70710678f;
        float halfP = 0.5f * u.framePointerSizePx;
        float dL = sdRotatedBox(pxCenter, pyCenter, u.frameCx - 0.5f * u.frameWinW, u.frameCy, halfP, halfP, kCos45, kCos45);
        float dR = sdRotatedBox(pxCenter, pyCenter, u.frameCx + 0.5f * u.frameWinW, u.frameCy, halfP, halfP, kCos45, kCos45);
        s.pointerAlpha = max(sdfMask(dL, 0.75f), sdfMask(dR, 0.75f)) * s.winMask;
        s.pointerRgb = float3(0.72f, 0.14f, 0.06f);
    }

    if (u.frameOuterShadow > 1e-4f && outerMask < 1.0f - 1e-4f) {
        float dsCx = u.frameOuterCx + 0.008f * u.frameScaleRef;
        float dsCy = u.frameOuterCy - 0.012f * u.frameScaleRef;
        float dsSoft = max(1.0f, 0.022f * u.frameScaleRef);
        float dDS = sdRoundedBox(pxCenter, pyCenter, dsCx, dsCy, u.frameOuterW, u.frameOuterH, u.frameOuterR);
        float dsFull = sdfMask(dDS, dsSoft);
        float dsCutout = sdfMask(dOuter + 1.5f * bezelOpacity, 0.75f);
        s.dropShadowAlpha = clamp(dsFull - dsCutout, 0.0f, 1.0f) * clamp(u.frameOuterShadow, 0.0f, 1.0f);
    }

    s.bezelAlpha = bezelRingMask * bezelOpacity;
    if (s.bezelAlpha > 1e-4f) {
        BezelHeightSampleGPU hc = evalBezelHeight(u, labelTex, pxCenter, pyCenter);
        BezelHeightSampleGPU hl = evalBezelHeight(u, labelTex, pxCenter - 1.0f, pyCenter);
        BezelHeightSampleGPU hr = evalBezelHeight(u, labelTex, pxCenter + 1.0f, pyCenter);
        BezelHeightSampleGPU hd = evalBezelHeight(u, labelTex, pxCenter, pyCenter - 1.0f);
        BezelHeightSampleGPU hu = evalBezelHeight(u, labelTex, pxCenter, pyCenter + 1.0f);

        float outerChamferW = max(1.25f, 1.25f * u.frameBevelPx);
        float innerChamferW = max(1.0f,  1.00f * u.frameBevelPx);

        float gx = 0.5f * (hr.h - hl.h);
        float gy = 0.5f * (hu.h - hd.h);
        float3 N = normalize(float3(-gx * outerChamferW, -gy * outerChamferW, 1.0f));

        float rx = 2.0f * N.z * N.x;
        float ry = 2.0f * N.z * N.y;

        float3 envRough = sampleStudioEnv(rx, ry, 0.46f);
        float3 envSatin = sampleStudioEnv(rx, ry, 0.16f);

        const float3 kKey = float3(-0.4782f,  0.5778f, 0.6575f);
        const float3 kRim = float3( 0.5504f, -0.5204f, 0.6505f);
        float ndotlKey = dot(N, kKey);
        float ndotlRim = max(0.0f, dot(N, kRim));
        float diffKey  = clamp((ndotlKey + 0.18f) / 1.18f, 0.0f, 1.0f);

        float hi = clamp(u.frameBevelHighlight, 0.0f, 1.0f);
        float sh = clamp(u.frameBevelShadow, 0.0f, 1.0f);
        float fresnel = pow(clamp(1.0f - N.z, 0.0f, 1.0f), 4.0f);

        float ambTerm = 0.16f + 0.34f * (1.0f - sh);
        float difTerm = (0.86f * diffKey + 0.16f * ndotlRim) * (0.35f + 0.78f * sh);
        float totalDiff = ambTerm + difTerm;

        float poreTone = 1.0f + hc.microNoise * (0.16f * clamp(u.frameCrinkleAmount, 0.0f, 1.5f));
        float3 albedo = clamp(float3(u.frameMetalR, u.frameMetalG, u.frameMetalB) * poreTone, 0.0f, 1.0f);

        float wearMix = 0.0f;
        if (u.frameEdgeWear > 1e-4f) {
            float invScale = 1.0f / max(1.0f, u.frameScaleRef);
            float nu = (pxCenter - u.frameOuterCx) * invScale;
            float nv = (pyCenter - u.frameOuterCy) * invScale;
            float dOutRidge = fabs(dOuter + outerChamferW * 0.90f);
            float dInRidge  = fabs(dWin   - innerChamferW * 0.90f);
            float ridgeOut = 1.0f - smoothstep(0.0f, max(1.8f, outerChamferW * 0.22f), dOutRidge);
            float ridgeIn  = 1.0f - smoothstep(0.0f, max(1.6f, innerChamferW * 0.24f), dInRidge);
            float ridge = max(ridgeOut, ridgeIn);
            if (ridge > 1e-4f) {
                float n1 = valueNoise2D(nu * 68.0f + 11.3f, nv * 68.0f - 7.1f);
                float n2 = valueNoise2D(nu * 190.0f + 3.7f, nv * 190.0f + 29.1f);
                float breakup = clamp(0.22f + 0.78f * n1 * (0.45f + 0.55f * n2), 0.0f, 1.0f);
                wearMix = clamp(ridge * breakup * clamp(u.frameEdgeWear, 0.0f, 1.0f) * 1.45f, 0.0f, 1.0f) * (1.0f - hc.headMask);
            }
            if (u.frameLabelAppearance == 2 && hc.labelCov > 1e-4f) {
                float embWear = hc.labelCov * clamp(u.frameEdgeWear, 0.0f, 1.0f) * 0.45f * hc.flatMask;
                wearMix = max(wearMix, embWear);
            }
        }

        float specRoughW = (0.22f + 0.14f * fresnel) * hi;
        float specSatinW = 0.0f;
        float metallicTint = 0.15f;

        if (wearMix > 1e-4f) {
            albedo = mix(albedo, float3(0.70f, 0.72f, 0.76f), wearMix);
            specRoughW = mix(specRoughW, 0.08f * hi, wearMix);
            specSatinW = max(specSatinW, (0.48f + 0.20f * fresnel) * hi * wearMix);
            metallicTint = mix(metallicTint, 0.80f, wearMix);
        }

        if (hc.headMask > 1e-4f) {
            albedo = mix(albedo, float3(0.44f, 0.46f, 0.50f), hc.headMask);
            specRoughW = mix(specRoughW, 0.05f * hi, hc.headMask);
            specSatinW = mix(specSatinW, (0.36f + 0.16f * fresnel) * hi, hc.headMask);
            metallicTint = mix(metallicTint, 0.85f, hc.headMask);
        }

        if (hc.labelCov > 1e-4f && hc.flatMask > 1e-4f) {
            float3 lblCol = clamp(float3(u.frameLabelColorR, u.frameLabelColorG, u.frameLabelColorB), 0.0f, 1.0f);
            if (u.frameLabelAppearance == 1) {
                float pA = hc.labelCov * 0.88f * hc.flatMask;
                albedo = mix(albedo, lblCol, pA);
                specRoughW = mix(specRoughW, 0.12f * hi, pA);
                specSatinW = mix(specSatinW, 0.14f * hi, pA);
                metallicTint = mix(metallicTint, 0.05f, pA);
            } else if (u.frameLabelAppearance == 3) {
                float pA = hc.labelCov * 0.94f * hc.flatMask;
                albedo = mix(albedo, lblCol, pA);
                specRoughW = mix(specRoughW, 0.06f * hi, pA);
                specSatinW = mix(specSatinW, (0.34f + 0.16f * fresnel) * hi, pA);
                metallicTint = mix(metallicTint, 0.04f, pA);
            }
        }

        float3 specTint = mix(float3(1.0f), clamp(albedo * 1.35f, 0.35f, 1.0f), metallicTint);
        float3 col = albedo * totalDiff + (envRough * specRoughW + envSatin * specSatinW) * specTint;

        float inLipAO = (1.0f - smoothstep(0.0f, innerChamferW * 0.65f, max(0.0f, dWin))) * 0.42f * sh;
        float csAO    = hc.csRingMask * 0.62f * sh;
        float slotAO  = hc.slotMask * 0.84f * sh;
        float lblAO = 0.0f;
        if (hc.labelCov > 1e-4f && hc.flatMask > 1e-4f) {
            float dClamped = clamp(u.frameLabelDepth, 0.0f, 1.0f);
            if (u.frameLabelAppearance == 0) {
                lblAO = hc.labelCov * 0.44f * dClamped * hc.flatMask;
            } else if (u.frameLabelAppearance == 1) {
                lblAO = hc.labelCov * 0.14f * dClamped * hc.flatMask;
            }
        }
        float ao = clamp(1.0f - min(0.90f, inLipAO + csAO + slotAO + lblAO), 0.0f, 1.0f);
        float3 lit = max(col * ao, float3(0.0f));
        float3 over = max(lit - float3(0.78f), float3(0.0f));
        s.bezelRgb = select(lit, float3(0.78f) + float3(0.22f) * (over / (over + float3(0.32f))), lit > float3(0.78f));
    }

    return s;
}

inline float4 compositeWithFrame(float4 tubeLinear,
                                 float3 glowLinear,
                                 float4 bgEnc,
                                 bool compositeOverBg,
                                 int cs,
                                 MetalFrameSampleGPU fs) {
    float tubeAlpha = clamp(tubeLinear.w, 0.0f, 1.0f);
    bool hasTube = tubeAlpha > 0.0f || tubeLinear.x > 0.0f || tubeLinear.y > 0.0f || tubeLinear.z > 0.0f;
    bool hasGlow = glowLinear.x > 1e-6f || glowLinear.y > 1e-6f || glowLinear.z > 1e-6f;
    bool hasFrame = fs.cavityAlpha > 1e-5f || fs.glassGlareAlpha > 1e-5f ||
                    fs.pointerAlpha > 1e-5f || fs.bezelAlpha > 1e-5f || fs.dropShadowAlpha > 1e-5f;

    if (!hasTube && !hasGlow && !hasFrame) {
        return compositeOverBg ? bgEnc : float4(0.0f);
    }

    float3 fgLin = float3(0.0f);
    float fgA = 0.0f;

    if (fs.dropShadowAlpha > 1e-5f) {
        float3 dsLin = displayRgbToWorkingLinear(float3(0.02f, 0.02f, 0.025f), cs);
        fgLin = dsLin * fs.dropShadowAlpha;
        fgA = fs.dropShadowAlpha;
    }

    if (hasTube || fs.cavityAlpha > 1e-5f || (hasGlow && fs.winMask > 1e-5f)) {
        float sh = fs.innerShadowFactor;
        float3 cavLin709 = decodeTransfer(float3(0.012f, 0.013f, 0.015f), 0);
        float cA = fs.cavityAlpha;
        float tA = tubeAlpha;
        float invTA = 1.0f - tA;

        float3 winRgb709 = max(tubeLinear.xyz, float3(0.0f)) * sh
                         + cavLin709 * (cA * sh) * invTA
                         + max(glowLinear, float3(0.0f)) * fs.winMask;
        float winA = clamp(tA + cA * invTA, 0.0f, 1.0f);
        float3 winWork = linear709ToWorking(winRgb709, cs);

        float invWinA = 1.0f - winA;
        fgLin = winWork + fgLin * invWinA;
        fgA = clamp(winA + fgA * invWinA, 0.0f, 1.0f);
    }

    if (fs.glassGlareAlpha > 1e-5f) {
        float3 glareLin = displayRgbToWorkingLinear(fs.glassGlareRgb, cs);
        float gA = fs.glassGlareAlpha;
        fgLin += glareLin * gA;
        fgA = clamp(fgA + gA * (1.0f - fgA), 0.0f, 1.0f);
    }

    if (fs.pointerAlpha > 1e-5f) {
        float3 ptrLin = displayRgbToWorkingLinear(fs.pointerRgb, cs);
        float pA = fs.pointerAlpha;
        fgLin = ptrLin * pA + fgLin * (1.0f - pA);
        fgA = clamp(pA + fgA * (1.0f - pA), 0.0f, 1.0f);
    }

    if (fs.bezelAlpha > 1e-5f) {
        float3 bezLin = displayRgbToWorkingLinear(fs.bezelRgb, cs);
        float bA = fs.bezelAlpha;
        fgLin = bezLin * bA + fgLin * (1.0f - bA);
        fgA = clamp(bA + fgA * (1.0f - bA), 0.0f, 1.0f);
    }

    float outsideWin = 1.0f - fs.winMask;
    bool hasOuterGlow = hasGlow && (outsideWin > 1e-5f);
    if (hasOuterGlow) {
        float3 outerGlow709 = max(glowLinear, float3(0.0f)) * (0.55f * outsideWin);
        fgLin += linear709ToWorking(outerGlow709, cs);
    }

    if (compositeOverBg) {
        float3 bgLin = decodeTransfer(bgEnc.xyz, cs);
        float invFgA = 1.0f - fgA;
        float3 compLin = fgLin + bgLin * invFgA;
        float3 outEnc = encodeTransfer(compLin, cs);
        float outA = clamp(fgA + bgEnc.w * invFgA, 0.0f, 1.0f);
        return float4(outEnc, outA);
    }

    float3 outEnc = encodeTransfer(fgLin, cs);
    float outA = fgA;
    if (hasOuterGlow && isDisplayReferred(cs)) {
        float glowLuma = max(outEnc.x, max(outEnc.y, outEnc.z));
        outA = max(outA, clamp(glowLuma, 0.0f, 1.0f));
    }
    return float4(outEnc, outA);
}

inline float4 synthesizeTube(texture2d_array<float, access::sample> layers,
                             texture2d_array<float, access::sample> sepLayers,
                             constant MetalUniforms& u,
                             uint2 id) {
    constexpr sampler s(coord::normalized, filter::linear, address::clamp_to_edge);
    float pxCenter = float(id.x) + 0.5f;
    float pyCenter = float(id.y) + 0.5f;
    float4 acc = float4(0.0f);

    for (int i = 0; i < u.digitCount; ++i) {
        int kind = u.slotKinds[i];
        if (kind == 3) { // BlankGap
            continue;
        }
        float x0 = u.rects[i * 4 + 0];
        float y0 = u.rects[i * 4 + 1];
        float x1 = u.rects[i * 4 + 2];
        float y1 = u.rects[i * 4 + 3];
        if (pxCenter < x0 || pxCenter >= x1 || pyCenter < y0 || pyCenter >= y1) {
            continue;
        }
        float tu = (pxCenter - x0) / (x1 - x0);
        float tv = 1.0f - ((pyCenter - y0) / (y1 - y0));
        float2 uv = float2(tu, tv);

        float3 rgb = float3(0.0f);
        float a = 0.0f;
        if (kind == 0) { // DigitTube
            float4 base = layers.sample(s, uv, 0);
            rgb = u.tubeAmbient * base.xyz;
            a = clamp(base.w, 0.0f, 1.0f);

            for (int d = 0; d < kNumDigits; ++d) {
                float wd = u.weights[i * kNumDigits + d];
                if (wd <= 1e-4f) continue;
                float4 delta = layers.sample(s, uv, 1 + d);
                rgb += (u.filamentBrightness * wd) * delta.xyz;
            }
        } else if ((kind == 1 || kind == 2) && u.hasSeparators != 0) {
            int baseIdx = (kind == 1) ? 0 : 2;
            float4 base = sepLayers.sample(s, uv, baseIdx);
            rgb = u.tubeAmbient * base.xyz;
            a = clamp(base.w, 0.0f, 1.0f);

            float w = u.weights[i * kNumDigits + 0];
            if (w > 1e-4f) {
                float4 delta = sepLayers.sample(s, uv, baseIdx + 1);
                rgb += (u.filamentBrightness * w) * delta.xyz;
            }
        } else {
            continue;
        }

        float invA = 1.0f - a;
        acc.xyz = rgb + acc.xyz * invA;
        acc.w = a + acc.w * invA;
    }
    return acc;
}

// Fast single-pass kernel when Glow == 0
kernel void NixieDirectKernel(texture2d_array<float, access::sample> layers [[texture(0)]],
                              texture2d_array<float, access::sample> sepLayers [[texture(1)]],
                              texture2d<float, access::read> labelTex [[texture(2)]],
                              const device float* srcBuf [[buffer(0)]],
                              device float* dstBuf [[buffer(1)]],
                              constant MetalUniforms& u [[buffer(2)]],
                              uint2 id [[thread_position_in_grid]]) {
    if (int(id.x) >= u.width || int(id.y) >= u.height) return;
    float pxCenter = float(id.x) + 0.5f;
    float pyCenter = float(id.y) + 0.5f;
    float4 tube = synthesizeTube(layers, sepLayers, u, id);
    float4 bg = float4(0.0f);
    if (u.compositeOverBg != 0 && u.hasSrcBuf != 0) {
        int sIdx = int(id.y) * u.srcRowFloats + int(id.x) * 4;
        bg = float4(srcBuf[sIdx + 0], srcBuf[sIdx + 1], srcBuf[sIdx + 2], srcBuf[sIdx + 3]);
    }
    float4 out;
    if (u.frameEnabled != 0) {
        MetalFrameSampleGPU fs = evalMetalFrame(u, labelTex, pxCenter, pyCenter);
        tube *= fs.winMask;
        out = compositeWithFrame(tube, float3(0.0f), bg, u.compositeOverBg != 0 && u.hasSrcBuf != 0, u.colorSpace, fs);
    } else {
        out = transformAndComposite(tube, float3(0.0f), bg, u.compositeOverBg != 0 && u.hasSrcBuf != 0, u.colorSpace);
    }
    int dIdx = int(id.y) * u.dstRowFloats + int(id.x) * 4;
    dstBuf[dIdx + 0] = out.x;
    dstBuf[dIdx + 1] = out.y;
    dstBuf[dIdx + 2] = out.z;
    dstBuf[dIdx + 3] = out.w;
}

// Glow Pass 1: Synthesize linear tube into transient buffer
kernel void NixieSynthesizeKernel(texture2d_array<float, access::sample> layers [[texture(0)]],
                                  texture2d_array<float, access::sample> sepLayers [[texture(1)]],
                                  texture2d<float, access::write> linearTex [[texture(2)]],
                                  constant MetalUniforms& u [[buffer(2)]],
                                  uint2 id [[thread_position_in_grid]]) {
    if (int(id.x) >= u.width || int(id.y) >= u.height) return;
    float4 tube = synthesizeTube(layers, sepLayers, u, id);
    if (u.frameEnabled != 0) {
        float wm = evalWindowMask(u, float(id.x) + 0.5f, float(id.y) + 0.5f);
        tube *= wm;
    }
    linearTex.write(tube, id);
}

// Glow Pass 2: Quarter-res downsample + threshold extraction
kernel void NixieBloomDownsampleKernel(texture2d<float, access::read> linearTex [[texture(0)]],
                                       texture2d<float, access::write> brightTex [[texture(1)]],
                                       constant MetalUniforms& u [[buffer(2)]],
                                       uint2 id [[thread_position_in_grid]]) {
    if (int(id.x) >= u.bloomWidth || int(id.y) >= u.bloomHeight) return;
    float3 sum = float3(0.0f);
    int count = 0;
    for (int dy = 0; dy < 4; ++dy) {
        int fy = int(id.y) * 4 + dy;
        if (fy >= u.height) continue;
        for (int dx = 0; dx < 4; ++dx) {
            int fx = int(id.x) * 4 + dx;
            if (fx >= u.width) continue;
            sum += linearTex.read(uint2(fx, fy)).xyz;
            count++;
        }
    }
    float3 avg = (count > 0) ? (sum / float(count)) : float3(0.0f);
    float3 br = max(avg - float3(kBloomThreshold), float3(0.0f));
    brightTex.write(float4(br, 1.0f), id);
}

// Glow Pass 3a: Horizontal separable Gaussian blur
kernel void NixieBloomBlurHKernel(texture2d<float, access::read> inTex [[texture(0)]],
                                  texture2d<float, access::write> outTex [[texture(1)]],
                                  constant MetalUniforms& u [[buffer(2)]],
                                  uint2 id [[thread_position_in_grid]]) {
    if (int(id.x) >= u.bloomWidth || int(id.y) >= u.bloomHeight) return;
    float3 acc = kGaussianHalfKernel[0] * inTex.read(id).xyz;
    for (int k = 1; k <= 8; ++k) {
        int xl = max(0, int(id.x) - k);
        int xr = min(u.bloomWidth - 1, int(id.x) + k);
        acc += kGaussianHalfKernel[k] * (inTex.read(uint2(xl, id.y)).xyz + inTex.read(uint2(xr, id.y)).xyz);
    }
    outTex.write(float4(acc, 1.0f), id);
}

// Glow Pass 3b: Vertical separable Gaussian blur
kernel void NixieBloomBlurVKernel(texture2d<float, access::read> inTex [[texture(0)]],
                                  texture2d<float, access::write> outTex [[texture(1)]],
                                  constant MetalUniforms& u [[buffer(2)]],
                                  uint2 id [[thread_position_in_grid]]) {
    if (int(id.x) >= u.bloomWidth || int(id.y) >= u.bloomHeight) return;
    float3 acc = kGaussianHalfKernel[0] * inTex.read(id).xyz;
    for (int k = 1; k <= 8; ++k) {
        int yl = max(0, int(id.y) - k);
        int yr = min(u.bloomHeight - 1, int(id.y) + k);
        acc += kGaussianHalfKernel[k] * (inTex.read(uint2(id.x, yl)).xyz + inTex.read(uint2(id.x, yr)).xyz);
    }
    outTex.write(float4(acc, 1.0f), id);
}

// Glow Pass 4: Upsample glow + color transform + premultiplied Over composite
kernel void NixieCompositeGlowKernel(texture2d<float, access::read> linearTex [[texture(0)]],
                                     texture2d<float, access::sample> glowTex [[texture(1)]],
                                     texture2d<float, access::read> labelTex [[texture(2)]],
                                     const device float* srcBuf [[buffer(0)]],
                                     device float* dstBuf [[buffer(1)]],
                                     constant MetalUniforms& u [[buffer(2)]],
                                     uint2 id [[thread_position_in_grid]]) {
    if (int(id.x) >= u.width || int(id.y) >= u.height) return;
    constexpr sampler s(coord::normalized, filter::linear, address::clamp_to_edge);
    float4 tube = linearTex.read(id);
    float2 uv = float2((float(id.x) + 0.5f) / float(u.width),
                       (float(id.y) + 0.5f) / float(u.height));
    float3 glow = glowTex.sample(s, uv).xyz * u.glowGain;
    float4 bg = float4(0.0f);
    if (u.compositeOverBg != 0 && u.hasSrcBuf != 0) {
        int sIdx = int(id.y) * u.srcRowFloats + int(id.x) * 4;
        bg = float4(srcBuf[sIdx + 0], srcBuf[sIdx + 1], srcBuf[sIdx + 2], srcBuf[sIdx + 3]);
    }
    float4 out;
    if (u.frameEnabled != 0) {
        MetalFrameSampleGPU fs = evalMetalFrame(u, labelTex, float(id.x) + 0.5f, float(id.y) + 0.5f);
        out = compositeWithFrame(tube, glow, bg, u.compositeOverBg != 0 && u.hasSrcBuf != 0, u.colorSpace, fs);
    } else {
        out = transformAndComposite(tube, glow, bg, u.compositeOverBg != 0 && u.hasSrcBuf != 0, u.colorSpace);
    }
    int dIdx = int(id.y) * u.dstRowFloats + int(id.x) * 4;
    dstBuf[dIdx + 0] = out.x;
    dstBuf[dIdx + 1] = out.y;
    dstBuf[dIdx + 2] = out.z;
    dstBuf[dIdx + 3] = out.w;
}
)METAL";

struct DevicePipelines {
    id<MTLComputePipelineState> direct = nil;
    id<MTLComputePipelineState> synthesize = nil;
    id<MTLComputePipelineState> bloomDown = nil;
    id<MTLComputePipelineState> bloomBlurH = nil;
    id<MTLComputePipelineState> bloomBlurV = nil;
    id<MTLComputePipelineState> compositeGlow = nil;
};

struct DeviceContext {
    DevicePipelines pipelines;
    std::unordered_map<std::string, id<MTLTexture>> assetTextures;
    std::unordered_map<std::string, id<MTLTexture>> sepTextures;
    std::unordered_map<uint64_t, id<MTLTexture>> labelTextures;
    std::deque<uint64_t> labelTextureOrder;
    id<MTLTexture> dummySepTex = nil;
    id<MTLTexture> dummyLabelTex = nil;
    id<MTLBuffer> dummySrcBuf = nil;
};

constexpr size_t kMaxCachedMetalLabelTextures = 32;

std::mutex& metalMutex() {
    static std::mutex m;
    return m;
}

std::unordered_map<uintptr_t, DeviceContext>& deviceContexts() {
    static std::unordered_map<uintptr_t, DeviceContext> map;
    return map;
}

id<MTLComputePipelineState> makePipeline(id<MTLDevice> device, id<MTLLibrary> lib, NSString* name) {
    id<MTLFunction> fn = [lib newFunctionWithName:name];
    if (!fn) {
        fprintf(stderr, "[NixieTube] Missing Metal function: %s\n", name.UTF8String);
        return nil;
    }
    NSError* err = nil;
    id<MTLComputePipelineState> pso = [device newComputePipelineStateWithFunction:fn error:&err];
    [fn release];
    if (!pso) {
        fprintf(stderr, "[NixieTube] Failed to create pipeline %s: %s\n",
                name.UTF8String, err ? err.localizedDescription.UTF8String : "unknown");
    }
    return pso;
}

bool ensurePipelines(id<MTLDevice> device, DeviceContext& ctx) {
    if (ctx.pipelines.direct != nil) return true;

    MTLCompileOptions* opts = [MTLCompileOptions new];
    NSError* err = nil;
    id<MTLLibrary> lib = [device newLibraryWithSource:@(kMetalShaderSource) options:opts error:&err];
    [opts release];
    if (!lib) {
        fprintf(stderr, "[NixieTube] Metal shader compile failed: %s\n",
                err ? err.localizedDescription.UTF8String : "unknown");
        return false;
    }

    ctx.pipelines.direct        = makePipeline(device, lib, @"NixieDirectKernel");
    ctx.pipelines.synthesize    = makePipeline(device, lib, @"NixieSynthesizeKernel");
    ctx.pipelines.bloomDown     = makePipeline(device, lib, @"NixieBloomDownsampleKernel");
    ctx.pipelines.bloomBlurH    = makePipeline(device, lib, @"NixieBloomBlurHKernel");
    ctx.pipelines.bloomBlurV    = makePipeline(device, lib, @"NixieBloomBlurVKernel");
    ctx.pipelines.compositeGlow = makePipeline(device, lib, @"NixieCompositeGlowKernel");
    [lib release];

    ctx.dummySrcBuf = [device newBufferWithLength:sizeof(float) * 4 options:MTLResourceStorageModePrivate];

    MTLTextureDescriptor* dsep = [[MTLTextureDescriptor alloc] init];
    dsep.textureType = MTLTextureType2DArray;
    dsep.pixelFormat = MTLPixelFormatRGBA16Float;
    dsep.width = 1;
    dsep.height = 1;
    dsep.arrayLength = kNumSepLayers;
    dsep.usage = MTLTextureUsageShaderRead;
    dsep.storageMode = MTLStorageModeShared;
    ctx.dummySepTex = [device newTextureWithDescriptor:dsep];
    [dsep release];

    MTLTextureDescriptor* dlbl = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Float
                                                                                    width:1
                                                                                   height:1
                                                                                mipmapped:NO];
    dlbl.usage = MTLTextureUsageShaderRead;
    dlbl.storageMode = MTLStorageModeShared;
    ctx.dummyLabelTex = [device newTextureWithDescriptor:dlbl];
    if (ctx.dummyLabelTex) {
        const float zeros[2] = {0.0f, 0.0f};
        [ctx.dummyLabelTex replaceRegion:MTLRegionMake2D(0, 0, 1, 1)
                             mipmapLevel:0
                               withBytes:zeros
                             bytesPerRow:sizeof(zeros)];
    }

    return ctx.pipelines.direct && ctx.pipelines.synthesize && ctx.pipelines.bloomDown &&
           ctx.pipelines.bloomBlurH && ctx.pipelines.bloomBlurV && ctx.pipelines.compositeGlow &&
           ctx.dummySepTex != nil && ctx.dummyLabelTex != nil;
}

id<MTLTexture> ensureSepTexture(id<MTLDevice> device, DeviceContext& ctx, const TubeAssetSet& assets) {
    if (!assets.hasSeparators) {
        return ctx.dummySepTex;
    }
    auto it = ctx.sepTextures.find(assets.cacheKey);
    if (it != ctx.sepTextures.end()) {
        return it->second;
    }

    MTLTextureDescriptor* desc = [[MTLTextureDescriptor alloc] init];
    desc.textureType = MTLTextureType2DArray;
    desc.pixelFormat = MTLPixelFormatRGBA16Float;
    desc.width = static_cast<NSUInteger>(assets.sepWidth);
    desc.height = static_cast<NSUInteger>(assets.sepHeight);
    desc.arrayLength = kNumSepLayers;
    desc.usage = MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModeShared;

    id<MTLTexture> tex = [device newTextureWithDescriptor:desc];
    [desc release];
    if (!tex) {
        fprintf(stderr, "[NixieTube] Failed to allocate separator MTLTextureType2DArray (%dx%dx4)\n",
                assets.sepWidth, assets.sepHeight);
        return ctx.dummySepTex;
    }

    const NSUInteger bytesPerRow = static_cast<NSUInteger>(assets.sepWidth) * 4 * sizeof(uint16_t);
    const MTLRegion region = MTLRegionMake2D(0, 0, static_cast<NSUInteger>(assets.sepWidth), static_cast<NSUInteger>(assets.sepHeight));
    for (int slice = 0; slice < kNumSepLayers; ++slice) {
        [tex replaceRegion:region
               mipmapLevel:0
                     slice:static_cast<NSUInteger>(slice)
                 withBytes:assets.sepLayersHalf[slice].data()
               bytesPerRow:bytesPerRow
             bytesPerImage:0];
    }

    ctx.sepTextures[assets.cacheKey] = tex;
    return tex;
}

id<MTLTexture> ensureAssetTexture(id<MTLDevice> device, DeviceContext& ctx, const TubeAssetSet& assets) {
    auto it = ctx.assetTextures.find(assets.cacheKey);
    if (it != ctx.assetTextures.end()) {
        return it->second;
    }

    MTLTextureDescriptor* desc = [[MTLTextureDescriptor alloc] init];
    desc.textureType = MTLTextureType2DArray;
    desc.pixelFormat = MTLPixelFormatRGBA16Float;
    desc.width = static_cast<NSUInteger>(assets.width);
    desc.height = static_cast<NSUInteger>(assets.height);
    desc.arrayLength = kNumAssetLayers;
    desc.usage = MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModeShared;

    id<MTLTexture> tex = [device newTextureWithDescriptor:desc];
    [desc release];
    if (!tex) {
        fprintf(stderr, "[NixieTube] Failed to allocate MTLTextureType2DArray (%dx%dx11)\n",
                assets.width, assets.height);
        return nil;
    }

    const NSUInteger bytesPerRow = static_cast<NSUInteger>(assets.width) * 4 * sizeof(uint16_t);
    const MTLRegion region = MTLRegionMake2D(0, 0, static_cast<NSUInteger>(assets.width), static_cast<NSUInteger>(assets.height));
    for (int slice = 0; slice < kNumAssetLayers; ++slice) {
        [tex replaceRegion:region
               mipmapLevel:0
                     slice:static_cast<NSUInteger>(slice)
                 withBytes:assets.layersHalf[slice].data()
               bytesPerRow:bytesPerRow
             bytesPerImage:0];
    }

    ctx.assetTextures[assets.cacheKey] = tex;
    return tex;
}

id<MTLTexture> ensureLabelTexture(id<MTLDevice> device,
                                  DeviceContext& ctx,
                                  const std::shared_ptr<const LabelRaster>& raster) {
    if (!raster || !raster->valid()) {
        return ctx.dummyLabelTex;
    }
    auto it = ctx.labelTextures.find(raster->cacheId);
    if (it != ctx.labelTextures.end()) {
        return it->second;
    }

    MTLTextureDescriptor* desc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRG32Float
                                                                                    width:static_cast<NSUInteger>(raster->width)
                                                                                   height:static_cast<NSUInteger>(raster->height)
                                                                                mipmapped:NO];
    desc.usage = MTLTextureUsageShaderRead;
    desc.storageMode = MTLStorageModeShared;
    id<MTLTexture> tex = [device newTextureWithDescriptor:desc];
    if (!tex) {
        fprintf(stderr, "[NixieTube] Failed to allocate label RG32Float texture (%dx%d)\n",
                raster->width, raster->height);
        return ctx.dummyLabelTex;
    }

    const NSUInteger bytesPerRow = static_cast<NSUInteger>(raster->width) * 2 * sizeof(float);
    [tex replaceRegion:MTLRegionMake2D(0, 0, static_cast<NSUInteger>(raster->width), static_cast<NSUInteger>(raster->height))
           mipmapLevel:0
             withBytes:raster->rgData.data()
           bytesPerRow:bytesPerRow];

    ctx.labelTextures[raster->cacheId] = tex;
    ctx.labelTextureOrder.push_back(raster->cacheId);
    while (ctx.labelTextureOrder.size() > kMaxCachedMetalLabelTextures) {
        const uint64_t evictId = ctx.labelTextureOrder.front();
        ctx.labelTextureOrder.pop_front();
        auto evIt = ctx.labelTextures.find(evictId);
        if (evIt != ctx.labelTextures.end()) {
            [evIt->second release];
            ctx.labelTextures.erase(evIt);
        }
    }
    return tex;
}

id<MTLTexture> makeTransientPrivateTexture(id<MTLDevice> device, int tw, int th, MTLPixelFormat fmt) {
    MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:fmt
                                                                                 width:static_cast<NSUInteger>(tw)
                                                                                height:static_cast<NSUInteger>(th)
                                                                             mipmapped:NO];
    d.usage = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
    d.storageMode = MTLStorageModePrivate;
    return [[device newTextureWithDescriptor:d] autorelease];
}

void dispatch2D(id<MTLComputeCommandEncoder> enc, id<MTLComputePipelineState> pso, int w, int h) {
    const NSUInteger tw = std::min<NSUInteger>(16, pso.threadExecutionWidth);
    const NSUInteger th = std::min<NSUInteger>(16, pso.maxTotalThreadsPerThreadgroup / tw);
    const MTLSize threadsPerGroup = MTLSizeMake(tw, th, 1);
    const MTLSize groups = MTLSizeMake((static_cast<NSUInteger>(w) + tw - 1) / tw,
                                       (static_cast<NSUInteger>(h) + th - 1) / th,
                                       1);
    [enc setComputePipelineState:pso];
    [enc dispatchThreadgroups:groups threadsPerThreadgroup:threadsPerGroup];
}

} // namespace

bool runMetalRender(void* pMetalCmdQ,
                    const TubeAssetSet& assets,
                    const RenderParams& params,
                    const void* pSrcBuf,
                    int srcRowFloats,
                    void* pDstBuf,
                    int dstRowFloats,
                    bool waitUntilCompleted) {
    if (!pMetalCmdQ || !pDstBuf || !assets.valid() || params.width <= 0 || params.height <= 0) {
        return false;
    }

    @autoreleasepool {
        id<MTLCommandQueue> queue = static_cast<id<MTLCommandQueue>>(pMetalCmdQ);
        id<MTLDevice> device = queue.device;
        if (!device) return false;

        const int bw = std::max(1, (params.width + 3) / 4);
        const int bh = std::max(1, (params.height + 3) / 4);
        const bool useBloom = params.glowIntensity > 1e-5f;

        const MetalFrameGeometry fg = computeMetalFrameGeometry(params.layout, params.frame);
        const bool hasLabel = fg.valid && fg.labelRaster && fg.labelRaster->valid();

        DevicePipelines pipelines;
        id<MTLTexture> assetTex = nil;
        id<MTLTexture> sepTex = nil;
        id<MTLTexture> labelTex = nil;
        id<MTLBuffer> dummySrc = nil;

        {
            std::lock_guard<std::mutex> lock(metalMutex());
            DeviceContext& ctx = deviceContexts()[reinterpret_cast<uintptr_t>(device)];
            if (!ensurePipelines(device, ctx)) return false;
            assetTex = ensureAssetTexture(device, ctx, assets);
            if (!assetTex) return false;
            sepTex = ensureSepTexture(device, ctx, assets);
            labelTex = hasLabel ? ensureLabelTexture(device, ctx, fg.labelRaster) : ctx.dummyLabelTex;
            // Retain labelTex for the duration of this command buffer in case another thread evicts it
            if (labelTex) [[labelTex retain] autorelease];
            pipelines = ctx.pipelines;
            dummySrc = ctx.dummySrcBuf;
        }

        const int effectiveSrcRow = (srcRowFloats >= params.width * 4) ? srcRowFloats : (params.width * 4);
        const int effectiveDstRow = (dstRowFloats >= params.width * 4) ? dstRowFloats : (params.width * 4);

        MetalUniforms u{};
        u.width = params.width;
        u.height = params.height;
        u.bloomWidth = bw;
        u.bloomHeight = bh;
        u.srcRowFloats = effectiveSrcRow;
        u.dstRowFloats = effectiveDstRow;
        u.digitCount = params.layout.digitCount;
        u.colorSpace = static_cast<int>(params.colorSpace);
        u.compositeOverBg = params.compositeOverBg ? 1 : 0;
        u.hasSrcBuf = (pSrcBuf != nullptr) ? 1 : 0;
        u.hasSeparators = assets.hasSeparators ? 1 : 0;
        u.filamentBrightness = params.filamentBrightness;
        u.tubeAmbient = params.tubeAmbient;
        u.glowGain = params.glowIntensity * kBloomGainScale;

        u.frameEnabled         = fg.valid ? 1 : 0;
        u.frameShowScrews      = params.frame.showScrews ? 1 : 0;
        u.frameShowPointers    = params.frame.showPointers ? 1 : 0;
        u.frameHasLabel        = hasLabel ? 1 : 0;
        u.frameLabelAppearance = static_cast<int>(params.frame.labelAppearance);
        u.frameLabelWidth      = hasLabel ? fg.labelRaster->width : 0;
        u.frameLabelHeight     = hasLabel ? fg.labelRaster->height : 0;

        u.frameCx              = fg.cx;
        u.frameCy              = fg.cy;
        u.frameWinW            = fg.winW;
        u.frameWinH            = fg.winH;
        u.frameWinR            = fg.winR;
        u.frameOuterCx         = fg.outerCx;
        u.frameOuterCy         = fg.outerCy;
        u.frameOuterW          = fg.outerW;
        u.frameOuterH          = fg.outerH;
        u.frameOuterR          = fg.outerR;
        u.frameScaleRef        = fg.scaleRef;
        u.frameBevelPx         = fg.bevelPx;
        u.frameScrewDiamPx     = fg.screwDiamPx;
        u.framePointerSizePx   = fg.pointerSizePx;
        for (int i = 0; i < 4; ++i) {
            u.frameScrewX[i] = fg.screwX[i];
            u.frameScrewY[i] = fg.screwY[i];
        }
        u.frameBoundHalfW      = fg.boundHalfW;
        u.frameBoundHalfH      = fg.boundHalfH;
        u.frameMetalR          = params.frame.metalColorR;
        u.frameMetalG          = params.frame.metalColorG;
        u.frameMetalB          = params.frame.metalColorB;
        u.frameBezelOpacity    = params.frame.bezelOpacity;
        u.frameCrinkleAmount   = params.frame.crinkleAmount;
        u.frameBevelHighlight  = params.frame.bevelHighlight;
        u.frameBevelShadow     = params.frame.bevelShadow;
        u.frameEdgeWear        = params.frame.edgeWear;
        u.frameGlassGlare      = params.frame.glassGlare;
        u.frameCavityOpacity   = params.frame.cavityOpacity;
        u.frameInnerShadow     = params.frame.innerShadow;
        u.frameOuterShadow     = params.frame.outerShadow;
        u.frameLabelOriginX    = fg.labelOriginX;
        u.frameLabelOriginY    = fg.labelOriginY;
        u.frameLabelDepth      = params.frame.labelDepth;
        u.frameLabelColorR     = params.frame.labelColorR;
        u.frameLabelColorG     = params.frame.labelColorG;
        u.frameLabelColorB     = params.frame.labelColorB;

        for (int i = 0; i < kMaxSlots; ++i) {
            u.slotKinds[i] = static_cast<int>(params.layout.slotKinds[i]);
            u.rects[i * 4 + 0] = params.layout.rects[i].x0;
            u.rects[i * 4 + 1] = params.layout.rects[i].y0;
            u.rects[i * 4 + 2] = params.layout.rects[i].x1;
            u.rects[i * 4 + 3] = params.layout.rects[i].y1;
            for (int d = 0; d < kNumDigits; ++d) {
                u.weights[i * kNumDigits + d] = params.weights.weights[i][d];
            }
        }

        id<MTLBuffer> srcBuf = pSrcBuf ? reinterpret_cast<id<MTLBuffer>>(const_cast<void*>(pSrcBuf)) : dummySrc;
        id<MTLBuffer> dstBuf = reinterpret_cast<id<MTLBuffer>>(pDstBuf);

        id<MTLCommandBuffer> cmdBuf = [queue commandBuffer];
        cmdBuf.label = @"NixieTubeRender";

        id<MTLComputeCommandEncoder> enc = [cmdBuf computeCommandEncoder];
        if (!useBloom) {
            [enc setTexture:assetTex atIndex:0];
            [enc setTexture:sepTex atIndex:1];
            [enc setTexture:labelTex atIndex:2];
            [enc setBuffer:srcBuf offset:0 atIndex:0];
            [enc setBuffer:dstBuf offset:0 atIndex:1];
            [enc setBytes:&u length:sizeof(u) atIndex:2];
            dispatch2D(enc, pipelines.direct, params.width, params.height);
        } else {
            id<MTLTexture> linearTex    = makeTransientPrivateTexture(device, params.width, params.height, MTLPixelFormatRGBA32Float);
            id<MTLTexture> brightTex    = makeTransientPrivateTexture(device, bw, bh, MTLPixelFormatRGBA32Float);
            id<MTLTexture> blurTempTex  = makeTransientPrivateTexture(device, bw, bh, MTLPixelFormatRGBA32Float);
            id<MTLTexture> blurFinalTex = makeTransientPrivateTexture(device, bw, bh, MTLPixelFormatRGBA32Float);
            if (!linearTex || !brightTex || !blurTempTex || !blurFinalTex) {
                [enc endEncoding];
                return false;
            }

            // Pass 1: Synthesize linear tube RGBA
            [enc setTexture:assetTex atIndex:0];
            [enc setTexture:sepTex atIndex:1];
            [enc setTexture:linearTex atIndex:2];
            [enc setBytes:&u length:sizeof(u) atIndex:2];
            dispatch2D(enc, pipelines.synthesize, params.width, params.height);
            [enc setTexture:nil atIndex:2];
            [enc memoryBarrierWithScope:MTLBarrierScopeTextures];

            // Pass 2: Quarter-res bright extract
            [enc setTexture:linearTex atIndex:0];
            [enc setTexture:brightTex atIndex:1];
            [enc setBytes:&u length:sizeof(u) atIndex:2];
            dispatch2D(enc, pipelines.bloomDown, bw, bh);
            [enc memoryBarrierWithScope:MTLBarrierScopeTextures];

            // Pass 3a: Horizontal Gaussian blur
            [enc setTexture:brightTex atIndex:0];
            [enc setTexture:blurTempTex atIndex:1];
            [enc setBytes:&u length:sizeof(u) atIndex:2];
            dispatch2D(enc, pipelines.bloomBlurH, bw, bh);
            [enc memoryBarrierWithScope:MTLBarrierScopeTextures];

            // Pass 3b: Vertical Gaussian blur
            [enc setTexture:blurTempTex atIndex:0];
            [enc setTexture:blurFinalTex atIndex:1];
            [enc setBytes:&u length:sizeof(u) atIndex:2];
            dispatch2D(enc, pipelines.bloomBlurV, bw, bh);
            [enc memoryBarrierWithScope:MTLBarrierScopeTextures];

            // Pass 4: Upsample glow + color transform + composite
            [enc setTexture:linearTex atIndex:0];
            [enc setTexture:blurFinalTex atIndex:1];
            [enc setTexture:labelTex atIndex:2];
            [enc setBuffer:srcBuf offset:0 atIndex:0];
            [enc setBuffer:dstBuf offset:0 atIndex:1];
            [enc setBytes:&u length:sizeof(u) atIndex:2];
            dispatch2D(enc, pipelines.compositeGlow, params.width, params.height);
        }

        [enc endEncoding];
        [cmdBuf commit];
        if (waitUntilCompleted) {
            [cmdBuf waitUntilCompleted];
        }
        return true;
    }
}

} // namespace nixie
