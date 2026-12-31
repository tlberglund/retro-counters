#include "NixieTubePlugin.h"

#include "AssetLoader.h"
#include "ColorTransform.h"
#include "CpuRenderer.h"
#include "DigitAnimator.h"
#include "Layout.h"
#include "TimeDateAnimator.h"
#ifdef __APPLE__
#include "MetalKernel.h"
#endif

#include "ofxsMultiThread.h"
#include "ofxsProcessing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace nixie {

namespace {

constexpr const char* kPluginGrouping             = "Nixie";
constexpr int kPluginVersionMajor                 = 1;
constexpr int kPluginVersionMinor                 = 0;

// Nixie Tube (Counter / Manual / Per-Digit)
constexpr const char* kTubePluginName             = "Nixie Tube";
constexpr const char* kTubePluginDescription      = "Physically-based multi-digit nixie tube display with additive HDR EXR synthesis and automatic cross-fading";
constexpr const char* kTubeFilterId               = "com.nixie.NixieTube";
constexpr const char* kTubeGeneratorId            = "com.nixie.NixieTubeGenerator";

// Nixie Clock (Time / Stopwatch / Countdown)
constexpr const char* kClockPluginName            = "Nixie Clock";
constexpr const char* kClockPluginDescription     = "Physically-based nixie tube clock, stopwatch, and countdown display with NE-2 colon/decimal bulbs and automatic cross-fading";
constexpr const char* kClockFilterId              = "com.nixie.NixieClock";
constexpr const char* kClockGeneratorId           = "com.nixie.NixieClockGenerator";

// Nixie Date (Gregorian Calendar)
constexpr const char* kDatePluginName             = "Nixie Date";
constexpr const char* kDatePluginDescription      = "Physically-based nixie tube Gregorian calendar date display with leap-year rollover, NE-2 separators, and automatic cross-fading";
constexpr const char* kDateFilterId               = "com.nixie.NixieDate";
constexpr const char* kDateGeneratorId            = "com.nixie.NixieDateGenerator";

// Shared parameter script names
constexpr const char* kParamLeadingZeros          = "leadingZeros";
constexpr const char* kParamDisplayPower          = "displayPower";
constexpr const char* kParamStepKeyframes         = "stepAtKeyframes";

constexpr const char* kParamGroupAnimation        = "grpAnimation";
constexpr const char* kParamFadeUnits             = "fadeUnits";
constexpr const char* kParamFadeDuration          = "fadeDuration";
constexpr const char* kParamFadeCurve             = "fadeCurve";
constexpr const char* kParamFadeAlignment         = "fadeAlignment";

constexpr const char* kParamGroupPowerFlicker     = "grpPowerFlicker";
constexpr const char* kParamWarmupDuration        = "pfWarmupDuration";
constexpr const char* kParamCooldownDuration      = "pfCooldownDuration";
constexpr const char* kParamTubeStagger           = "pfTubeStagger";
constexpr const char* kParamStaggerOrder          = "pfStaggerOrder";
constexpr const char* kParamIgnitionSputter       = "pfIgnitionSputter";
constexpr const char* kParamSteadyFlicker         = "pfSteadyFlicker";
constexpr const char* kParamFlickerSpeed          = "pfFlickerSpeed";
constexpr const char* kParamAgingGrit             = "pfAgingGrit";
constexpr const char* kParamFlickerSeed           = "pfFlickerSeed";

constexpr const char* kParamGroupLayout           = "grpLayout";
constexpr const char* kParamScale                 = "scale";
constexpr const char* kParamPosition              = "position";
constexpr const char* kParamTubeSpacing           = "tubeSpacing";
constexpr const char* kParamSeparatorSpacing      = "separatorSpacing";

constexpr const char* kParamGroupLook             = "grpLook";
constexpr const char* kParamColorSpace            = "outputColorSpace";
constexpr const char* kParamBrightness            = "filamentBrightness";
constexpr const char* kParamAmbient               = "tubeAmbient";
constexpr const char* kParamGlow                  = "glowIntensity";
constexpr const char* kParamCompositeOver         = "compositeOverInput";

constexpr const char* kParamGroupMetalFrame       = "grpMetalFrame";
constexpr const char* kParamFrameShow             = "frameShow";
constexpr const char* kParamFrameWinHeight        = "frameWinHeight";
constexpr const char* kParamFrameWinWidthPad      = "frameWinWidthPad";
constexpr const char* kParamFrameYOffset          = "frameYOffset";
constexpr const char* kParamFrameScale            = "frameScale";
constexpr const char* kParamFrameCornerRadius     = "frameCornerRadius";
constexpr const char* kParamFrameShowScrews       = "frameShowScrews";
constexpr const char* kParamFrameShowPointers     = "frameShowPointers";
constexpr const char* kParamFrameMetalColor       = "frameMetalColor";
constexpr const char* kParamFrameBezelOpacity     = "frameBezelOpacity";
constexpr const char* kParamFrameCrinkle          = "frameCrinkle";
constexpr const char* kParamFrameBevelHi          = "frameBevelHighlight";
constexpr const char* kParamFrameBevelSh          = "frameBevelShadow";
constexpr const char* kParamFrameEdgeWear         = "frameEdgeWear";
constexpr const char* kParamFrameGlassGlare       = "frameGlassGlare";
constexpr const char* kParamFrameCavityOpacity    = "frameCavityOpacity";
constexpr const char* kParamFrameInnerShadow      = "frameInnerShadow";
constexpr const char* kParamFrameOuterShadow      = "frameOuterShadow";
constexpr const char* kParamFramePadTop           = "framePadTop";
constexpr const char* kParamFramePadBottom        = "framePadBottom";
constexpr const char* kParamFramePadLeft          = "framePadLeft";
constexpr const char* kParamFramePadRight         = "framePadRight";
constexpr const char* kParamFrameBevelWidth       = "frameBevelWidth";
constexpr const char* kParamFrameScrewSize        = "frameScrewSize";
constexpr const char* kParamFrameScrewOffset      = "frameScrewOffset";
constexpr const char* kParamFramePointerSize      = "framePointerSize";

constexpr const char* kParamGroupFrameLabel       = "grpFrameLabel";
constexpr const char* kParamLabelText             = "frameLabelText";
constexpr const char* kParamLabelFont             = "frameLabelFont";
constexpr const char* kParamLabelCustomFont       = "frameLabelCustomFont";
constexpr const char* kParamLabelSize             = "frameLabelSize";
constexpr const char* kParamLabelTracking         = "frameLabelTracking";
constexpr const char* kParamLabelAnchor           = "frameLabelAnchor";
constexpr const char* kParamLabelOffsetX          = "frameLabelOffsetX";
constexpr const char* kParamLabelOffsetY          = "frameLabelOffsetY";
constexpr const char* kParamLabelAppearance       = "frameLabelAppearance";
constexpr const char* kParamLabelDepth            = "frameLabelDepth";
constexpr const char* kParamLabelColor            = "frameLabelColor";

constexpr const char* kParamGroupAssets           = "grpAssets";
constexpr const char* kParamCustomAssets          = "customAssetFolder";

// Nixie Tube (Counter) parameter names
constexpr const char* kParamGroupDisplay          = "grpDisplay";
constexpr const char* kParamMode                  = "mode";
constexpr const char* kParamDigitCount            = "digitCount";

constexpr const char* kParamGroupManual           = "grpManual";
constexpr const char* kParamValue                 = "value";

constexpr const char* kParamGroupCounter          = "grpCounter";
constexpr const char* kParamStartValue            = "counterStartValue";
constexpr const char* kParamRate                  = "counterRate";
constexpr const char* kParamStartFrame            = "counterStartFrame";
constexpr const char* kParamUseStopValue          = "counterUseStop";
constexpr const char* kParamStopValue             = "counterStopValue";

constexpr const char* kParamGroupPerDigit         = "grpPerDigit";
constexpr const char* kParamPerDigitStep          = "perDigitStepAtKeyframes";

// Nixie Clock parameter names
constexpr const char* kParamGroupClockTime        = "grpClockTime";
constexpr const char* kParamClockHours            = "clockHours";
constexpr const char* kParamClockMinutes          = "clockMinutes";
constexpr const char* kParamClockSeconds          = "clockSeconds";
constexpr const char* kParamClockMilliseconds     = "clockMilliseconds";
constexpr const char* kParamClockAutoTickRate     = "clockAutoTickRate";
constexpr const char* kParamClockTickStartFrame   = "clockTickStartFrame";

constexpr const char* kParamGroupClockFormat      = "grpClockFormat";
constexpr const char* kParamClockShowHours        = "clockShowHours";
constexpr const char* kParamClockShowMinutes      = "clockShowMinutes";
constexpr const char* kParamClockShowSeconds      = "clockShowSeconds";
constexpr const char* kParamClockFracDigits       = "clockFracDigits";
constexpr const char* kParamClockHoursMode        = "clockHoursMode";
constexpr const char* kParamClockColonMode        = "clockColonMode";

// Nixie Date parameter names
constexpr const char* kParamGroupDateValue        = "grpDateValue";
constexpr const char* kParamDateYear              = "dateYear";
constexpr const char* kParamDateMonth             = "dateMonth";
constexpr const char* kParamDateDay               = "dateDay";

constexpr const char* kParamGroupDateFormat       = "grpDateFormat";
constexpr const char* kParamDateShowYear          = "dateShowYear";
constexpr const char* kParamDateShowMonth         = "dateShowMonth";
constexpr const char* kParamDateShowDay           = "dateShowDay";
constexpr const char* kParamDateOrder             = "dateOrder";
constexpr const char* kParamDateYearFormat        = "dateYearFormat";
constexpr const char* kParamDateSeparator         = "dateSeparator";

std::string digitParamName(int index1Based) {
    return "digit" + std::to_string(index1Based);
}

// Helper to build a ParamTrack from an OpenFX ValueParam with safe keyframe inspection
// and automatic fallback to host getValueAtTime() when keyframes are unavailable.
template <typename ValueT, typename OfxParamT, typename ValueConvFn>
ParamTrack buildParamTrack(OfxParamT* param, double currentTime, ValueConvFn&& conv) {
    ParamTrack track;
    if (!param) return track;

    ValueT curVal{};
    param->getValueAtTime(currentTime, curVal);
    track.constantValue = conv(curVal);
    track.evalAt = [param, conv](double t) -> double {
        try {
            ValueT v{};
            param->getValueAtTime(t, v);
            return conv(v);
        } catch (...) {
            ValueT v{};
            param->getValue(v);
            return conv(v);
        }
    };

    try {
        const unsigned int numKeys = param->getNumKeys();
        if (numKeys > 0) {
            track.keyframes.reserve(numKeys);
            for (unsigned int k = 0; k < numKeys; ++k) {
                const double kt = param->getKeyTime(static_cast<int>(k));
                ValueT kv{};
                param->getValueAtTime(kt, kv);
                track.keyframes.push_back({kt, conv(kv)});
            }
            std::sort(track.keyframes.begin(), track.keyframes.end(),
                      [](const Keyframe& a, const Keyframe& b) { return a.time < b.time; });
        }
    } catch (...) {
        track.keyframes.clear();
    }

    return track;
}

class NixieImageProcessor : public OFX::ImageProcessor {
public:
    explicit NixieImageProcessor(OFX::ImageEffect& instance)
        : OFX::ImageProcessor(instance) {}

    void setAssets(std::shared_ptr<const TubeAssetSet> assets) { m_Assets = std::move(assets); }
    void setSrcImg(OFX::Image* srcImg) { m_SrcImg = srcImg; }
    void setRenderParams(const RenderParams& params) { m_Params = params; }

    void preProcess() override {
        if (!m_Assets || !m_Assets->valid()) return;
        if (!_isEnabledMetalRender && m_Params.glowIntensity > 1e-5f) {
            prepareCpuBloom(*m_Assets, m_Params, m_CpuBloom);
            m_HasCpuBloom = true;
        } else {
            m_HasCpuBloom = false;
        }
    }

    void processImagesMetal() override {
#ifdef __APPLE__
        if (!m_Assets || !m_Assets->valid() || !_dstImg) return;
        void* dstBuf = _dstImg->getPixelData();
        const void* srcBuf = m_SrcImg ? m_SrcImg->getPixelData() : nullptr;
        const int dstRowBytes = _dstImg->getRowBytes();
        const int srcRowBytes = m_SrcImg ? m_SrcImg->getRowBytes() : 0;
        const int dstRowFloats = (dstRowBytes > 0 && (dstRowBytes % 4 == 0)) ? (dstRowBytes / 4) : 0;
        const int srcRowFloats = (srcRowBytes > 0 && (srcRowBytes % 4 == 0)) ? (srcRowBytes / 4) : 0;
        const bool ok = runMetalRender(_pMetalCmdQ, *m_Assets, m_Params,
                                       srcBuf, srcRowFloats,
                                       dstBuf, dstRowFloats, false);
        if (!ok) {
            fprintf(stderr, "[NixieTube] runMetalRender failed (cmdQ=%p dst=%p %dx%d dstRowBytes=%d)\n",
                    _pMetalCmdQ, dstBuf, m_Params.width, m_Params.height, dstRowBytes);
        }
#endif
    }

    void multiThreadProcessImages(OfxRectI procWindow) override {
        if (!m_Assets || !m_Assets->valid() || !_dstImg) return;

        const OfxRectI& dstBounds = _dstImg->getBounds();
        const int originX = dstBounds.x1;
        const int originY = dstBounds.y1;
        const CpuBloomState* bloomPtr = m_HasCpuBloom ? &m_CpuBloom : nullptr;

        const int winX1 = procWindow.x1 - originX;
        const int winX2 = procWindow.x2 - originX;
        const bool useBloom = (m_Params.glowIntensity > 1e-5f) && bloomPtr != nullptr &&
                              bloomPtr->fullWidth == m_Params.width &&
                              bloomPtr->fullHeight == m_Params.height;
        const float glowGain = m_Params.glowIntensity * kBloomGainScale;
        const float invW = 1.0f / static_cast<float>(std::max(1, m_Params.width));
        const float invH = 1.0f / static_cast<float>(std::max(1, m_Params.height));

        const int dstRowBytes = _dstImg->getRowBytes();
        const bool positiveDst = (dstRowBytes > 0) && (dstRowBytes % static_cast<int>(sizeof(float)) == 0);
        const bool srcOk = !m_SrcImg ||
                           (m_SrcImg->getRowBytes() > 0 &&
                            m_SrcImg->getRowBytes() % static_cast<int>(sizeof(float)) == 0 &&
                            m_SrcImg->getBounds().x1 == originX &&
                            m_SrcImg->getBounds().y1 == originY);

        if (positiveDst && srcOk) {
            float* dstBase = static_cast<float*>(_dstImg->getPixelAddress(originX, originY));
            const float* srcBase = m_SrcImg ? static_cast<const float*>(m_SrcImg->getPixelAddress(originX, originY)) : nullptr;
            const int dstRowFloats = dstRowBytes / static_cast<int>(sizeof(float));
            const int srcRowFloats = m_SrcImg ? (m_SrcImg->getRowBytes() / static_cast<int>(sizeof(float))) : 0;
            renderCpuWindow(*m_Assets, m_Params, bloomPtr,
                            srcBase, srcRowFloats,
                            dstBase, dstRowFloats,
                            winX1, procWindow.y1 - originY, winX2, procWindow.y2 - originY);
            return;
        }

        std::vector<float> rowSrc;
        if (m_SrcImg && m_Params.compositeOverBg) {
            rowSrc.resize(static_cast<size_t>(m_Params.width) * 4, 0.0f);
        }
        const MetalFrameGeometry frameGeom = computeMetalFrameGeometry(m_Params.layout, m_Params.frame);

        for (int py = procWindow.y1; py < procWindow.y2; ++py) {
            if (_effect.abort()) break;
            const int localY = py - originY;
            if (localY < 0 || localY >= m_Params.height) continue;
            const float pyCenter = static_cast<float>(localY) + 0.5f;

            if (m_SrcImg && m_Params.compositeOverBg) {
                for (int px = procWindow.x1; px < procWindow.x2; ++px) {
                    const int lx = px - originX;
                    const float* sp = static_cast<const float*>(m_SrcImg->getPixelAddress(px, py));
                    if (sp) {
                        rowSrc[lx * 4 + 0] = sp[0];
                        rowSrc[lx * 4 + 1] = sp[1];
                        rowSrc[lx * 4 + 2] = sp[2];
                        rowSrc[lx * 4 + 3] = sp[3];
                    } else {
                        rowSrc[lx * 4 + 0] = rowSrc[lx * 4 + 1] = rowSrc[lx * 4 + 2] = rowSrc[lx * 4 + 3] = 0.0f;
                    }
                }
            }

            for (int px = procWindow.x1; px < procWindow.x2; ++px) {
                const int lx = px - originX;
                float* dp = static_cast<float*>(_dstImg->getPixelAddress(px, py));
                if (!dp) continue;
                const float pxCenter = static_cast<float>(lx) + 0.5f;

                Float4 tubeLinear{0.0f, 0.0f, 0.0f, 0.0f};
                Float3 glowLinear{0.0f, 0.0f, 0.0f};
                if (useBloom) {
                    tubeLinear = bloomPtr->linearTube[static_cast<size_t>(localY) * static_cast<size_t>(m_Params.width) + static_cast<size_t>(lx)];
                    const float u = pxCenter * invW;
                    const float v = pyCenter * invH;
                    const int bw = bloomPtr->bloomWidth;
                    const int bh = bloomPtr->bloomHeight;
                    const int bx = std::max(0, std::min(bw - 1, static_cast<int>(u * bw)));
                    const int by = std::max(0, std::min(bh - 1, static_cast<int>(v * bh)));
                    const Float3& g = bloomPtr->blurredGlow[static_cast<size_t>(by) * static_cast<size_t>(bw) + static_cast<size_t>(bx)];
                    glowLinear = {g.r * glowGain, g.g * glowGain, g.b * glowGain};
                } else {
                    tubeLinear = synthesizeTubePixel(*m_Assets, m_Params, lx, localY);
                    if (frameGeom.valid) {
                        const float wm = evaluateMetalFrameWindowMask(frameGeom, pxCenter, pyCenter);
                        tubeLinear.r *= wm;
                        tubeLinear.g *= wm;
                        tubeLinear.b *= wm;
                        tubeLinear.a *= wm;
                    }
                }
                Float4 bg{0.0f, 0.0f, 0.0f, 0.0f};
                if (!rowSrc.empty()) {
                    bg = {rowSrc[lx * 4 + 0], rowSrc[lx * 4 + 1], rowSrc[lx * 4 + 2], rowSrc[lx * 4 + 3]};
                }
                Float4 out;
                if (frameGeom.valid) {
                    const MetalFrameSample fs = evaluateMetalFramePixel(frameGeom, m_Params.frame, pxCenter, pyCenter);
                    out = compositeMetalFramePixel(tubeLinear, glowLinear, bg, !rowSrc.empty(), m_Params.colorSpace, fs);
                } else {
                    out = transformAndCompositePixel(tubeLinear, glowLinear, bg, !rowSrc.empty(), m_Params.colorSpace);
                }
                dp[0] = out.r;
                dp[1] = out.g;
                dp[2] = out.b;
                dp[3] = out.a;
            }
        }
    }

private:
    std::shared_ptr<const TubeAssetSet> m_Assets;
    OFX::Image* m_SrcImg = nullptr;
    RenderParams m_Params;
    CpuBloomState m_CpuBloom;
    bool m_HasCpuBloom = false;
};

// ============================================================================
// Shared Base Plugin for Nixie Tube, Nixie Clock, and Nixie Date
// ============================================================================

class NixieBasePlugin : public OFX::ImageEffect {
public:
    NixieBasePlugin(OfxImageEffectHandle handle, bool hasSeparatorSpacing)
        : OFX::ImageEffect(handle), m_HasSeparatorSpacing(hasSeparatorSpacing) {
        m_DstClip = fetchClip(kOfxImageEffectOutputClipName);
        if (getContext() != OFX::eContextGenerator) {
            m_SrcClip = fetchClip(kOfxImageEffectSimpleSourceClipName);
            m_CompositeOver = fetchBooleanParam(kParamCompositeOver);
        }

        m_LeadingZeros  = fetchBooleanParam(kParamLeadingZeros);
        m_DisplayPower  = fetchBooleanParam(kParamDisplayPower);

        m_FadeUnits     = fetchChoiceParam(kParamFadeUnits);
        m_FadeDuration  = fetchDoubleParam(kParamFadeDuration);
        m_FadeCurve     = fetchChoiceParam(kParamFadeCurve);
        m_FadeAlignment = fetchChoiceParam(kParamFadeAlignment);

        m_WarmupDuration   = fetchDoubleParam(kParamWarmupDuration);
        m_CooldownDuration = fetchDoubleParam(kParamCooldownDuration);
        m_TubeStagger      = fetchDoubleParam(kParamTubeStagger);
        m_StaggerOrder     = fetchChoiceParam(kParamStaggerOrder);
        m_IgnitionSputter  = fetchDoubleParam(kParamIgnitionSputter);
        m_SteadyFlicker    = fetchDoubleParam(kParamSteadyFlicker);
        m_FlickerSpeed     = fetchDoubleParam(kParamFlickerSpeed);
        m_AgingGrit        = fetchDoubleParam(kParamAgingGrit);
        m_FlickerSeed      = fetchIntParam(kParamFlickerSeed);

        m_Scale         = fetchDoubleParam(kParamScale);
        m_Position      = fetchDouble2DParam(kParamPosition);
        m_TubeSpacing   = fetchDoubleParam(kParamTubeSpacing);
        if (m_HasSeparatorSpacing) {
            m_SeparatorSpacing = fetchDoubleParam(kParamSeparatorSpacing);
        }

        m_ColorSpace    = fetchChoiceParam(kParamColorSpace);
        m_Brightness    = fetchDoubleParam(kParamBrightness);
        m_Ambient       = fetchDoubleParam(kParamAmbient);
        m_Glow          = fetchDoubleParam(kParamGlow);

        m_FrameShow         = fetchBooleanParam(kParamFrameShow);
        m_FrameWinHeight    = fetchDoubleParam(kParamFrameWinHeight);
        m_FrameWinWidthPad  = fetchDoubleParam(kParamFrameWinWidthPad);
        m_FrameYOffset      = fetchDoubleParam(kParamFrameYOffset);
        m_FrameScale        = fetchDoubleParam(kParamFrameScale);
        m_FrameCornerRadius = fetchDoubleParam(kParamFrameCornerRadius);
        m_FrameShowScrews   = fetchBooleanParam(kParamFrameShowScrews);
        m_FrameShowPointers = fetchBooleanParam(kParamFrameShowPointers);
        m_FrameMetalColor   = fetchRGBParam(kParamFrameMetalColor);
        m_FrameBezelOpacity = fetchDoubleParam(kParamFrameBezelOpacity);
        m_FrameCrinkle      = fetchDoubleParam(kParamFrameCrinkle);
        m_FrameBevelHi       = fetchDoubleParam(kParamFrameBevelHi);
        m_FrameBevelSh       = fetchDoubleParam(kParamFrameBevelSh);
        m_FrameEdgeWear      = fetchDoubleParam(kParamFrameEdgeWear);
        m_FrameGlassGlare    = fetchDoubleParam(kParamFrameGlassGlare);
        m_FrameCavityOpacity = fetchDoubleParam(kParamFrameCavityOpacity);
        m_FrameInnerShadow   = fetchDoubleParam(kParamFrameInnerShadow);
        m_FrameOuterShadow   = fetchDoubleParam(kParamFrameOuterShadow);
        m_FramePadTop        = fetchDoubleParam(kParamFramePadTop);
        m_FramePadBottom     = fetchDoubleParam(kParamFramePadBottom);
        m_FramePadLeft       = fetchDoubleParam(kParamFramePadLeft);
        m_FramePadRight      = fetchDoubleParam(kParamFramePadRight);
        m_FrameBevelWidth    = fetchDoubleParam(kParamFrameBevelWidth);
        m_FrameScrewSize     = fetchDoubleParam(kParamFrameScrewSize);
        m_FrameScrewOffset   = fetchDoubleParam(kParamFrameScrewOffset);
        m_FramePointerSize   = fetchDoubleParam(kParamFramePointerSize);

        m_GrpFrameLabel      = fetchGroupParam(kParamGroupFrameLabel);
        m_LabelText          = fetchStringParam(kParamLabelText);
        m_LabelFont          = fetchChoiceParam(kParamLabelFont);
        m_LabelCustomFont    = fetchStringParam(kParamLabelCustomFont);
        m_LabelSize          = fetchDoubleParam(kParamLabelSize);
        m_LabelTracking      = fetchDoubleParam(kParamLabelTracking);
        m_LabelAnchor        = fetchChoiceParam(kParamLabelAnchor);
        m_LabelOffsetX       = fetchDoubleParam(kParamLabelOffsetX);
        m_LabelOffsetY       = fetchDoubleParam(kParamLabelOffsetY);
        m_LabelAppearance    = fetchChoiceParam(kParamLabelAppearance);
        m_LabelDepth         = fetchDoubleParam(kParamLabelDepth);
        m_LabelColor         = fetchRGBParam(kParamLabelColor);

        m_CustomAssets  = fetchStringParam(kParamCustomAssets);

        updateFrameVisibility();
    }

    void changedParam(const OFX::InstanceChangedArgs& /*args*/, const std::string& paramName) override {
        if (paramName == kParamFrameShow ||
            paramName == kParamFrameShowScrews ||
            paramName == kParamFrameShowPointers ||
            paramName == kParamLabelFont ||
            paramName == kParamLabelAppearance) {
            updateFrameVisibility();
        }
    }

    void getClipPreferences(OFX::ClipPreferencesSetter& clipPreferences) override {
        if (m_DstClip) {
            clipPreferences.setClipComponents(*m_DstClip, OFX::ePixelComponentRGBA);
            if (OFX::getImageEffectHostDescription()->supportsMultipleClipDepths) {
                clipPreferences.setClipBitDepth(*m_DstClip, OFX::eBitDepthFloat);
            }
        }
        clipPreferences.setOutputPremultiplication(OFX::eImagePreMultiplied);
        clipPreferences.setOutputFrameVarying(true);
    }

    void render(const OFX::RenderArguments& args) override {
        std::unique_ptr<OFX::Image> dst(m_DstClip->fetchImage(args.time));
        if (!dst) {
            OFX::throwSuiteStatusException(kOfxStatFailed);
        }

        const auto dstDepth = dst->getPixelDepth();
        const auto dstComp  = dst->getPixelComponents();
        const bool validDstComp = (dstComp == OFX::ePixelComponentRGBA) ||
                                  (getContext() == OFX::eContextGenerator && dstComp == OFX::ePixelComponentNone);
        if (dstDepth != OFX::eBitDepthFloat || !validDstComp) {
            OFX::throwSuiteStatusException(kOfxStatErrUnsupported);
        }

        std::string customDir;
        try {
            m_CustomAssets->getValueAtTime(args.time, customDir);
        } catch (...) {
            customDir.clear();
        }

        bool usedFallback = false;
        std::string assetErr;
        auto assets = AssetCache::instance().getOrLoad(customDir, "", &usedFallback, &assetErr);
        if (!assets || !assets->valid()) {
            fprintf(stderr, "[NixieTube] Asset load failed: %s\n", assetErr.c_str());
            OFX::throwSuiteStatusException(kOfxStatFailed);
        }

        const bool isFilter = (getContext() != OFX::eContextGenerator) && (m_SrcClip != nullptr);
        const bool compositeOver = isFilter && m_CompositeOver && m_CompositeOver->getValueAtTime(args.time);

        std::unique_ptr<OFX::Image> src;
        if (compositeOver) {
            src.reset(m_SrcClip->fetchImage(args.time));
            if (src && (src->getPixelDepth() != dst->getPixelDepth() ||
                        src->getPixelComponents() != dst->getPixelComponents())) {
                OFX::throwSuiteStatusException(kOfxStatErrValue);
            }
        }

        const OfxRectI& bounds = dst->getBounds();
        const int frameW = bounds.x2 - bounds.x1;
        const int frameH = bounds.y2 - bounds.y1;

        double fps = 0.0;
        try {
            fps = m_DstClip->getFrameRate();
        } catch (...) {
            fps = 0.0;
        }
        if (fps <= 0.0) {
            try {
                fps = getFrameRate();
            } catch (...) {
                fps = 0.0;
            }
        }
        if (fps <= 0.0) fps = 24.0;

        OfxRectI clampedWindow = args.renderWindow;
        clampedWindow.x1 = std::max(bounds.x1, clampedWindow.x1);
        clampedWindow.y1 = std::max(bounds.y1, clampedWindow.y1);
        clampedWindow.x2 = std::min(bounds.x2, clampedWindow.x2);
        clampedWindow.y2 = std::min(bounds.y2, clampedWindow.y2);

        FadeSettings fade;
        int fadeUnitsIdx = 0;
        m_FadeUnits->getValueAtTime(args.time, fadeUnitsIdx);
        fade.units = (fadeUnitsIdx == 1) ? FadeUnits::Seconds : FadeUnits::Frames;
        fade.duration = std::max(0.0, m_FadeDuration->getValueAtTime(args.time));

        int fadeCurveIdx = 2;
        m_FadeCurve->getValueAtTime(args.time, fadeCurveIdx);
        fade.curve = static_cast<FadeCurve>(std::max(0, std::min(2, fadeCurveIdx)));

        int fadeAlignIdx = 0;
        m_FadeAlignment->getValueAtTime(args.time, fadeAlignIdx);
        fade.alignment = static_cast<FadeAlignment>(std::max(0, std::min(2, fadeAlignIdx)));

        const ParamTrack powerTrack = buildParamTrack<bool>(
            m_DisplayPower, args.time, [](bool b) -> double { return b ? 1.0 : 0.0; });

        PowerFlickerConfig pf;
        pf.durationUnits    = fade.units;
        pf.warmupDuration   = std::max(0.0, m_WarmupDuration->getValueAtTime(args.time));
        pf.cooldownDuration = std::max(0.0, m_CooldownDuration->getValueAtTime(args.time));
        pf.tubeStagger      = std::max(0.0, m_TubeStagger->getValueAtTime(args.time));
        int staggerIdx = 0;
        m_StaggerOrder->getValueAtTime(args.time, staggerIdx);
        pf.staggerOrder     = static_cast<StaggerOrder>(std::max(0, std::min(2, staggerIdx)));
        pf.ignitionSputter  = std::max(0.0, std::min(1.0, m_IgnitionSputter->getValueAtTime(args.time)));
        pf.steadyFlicker    = std::max(0.0, std::min(1.0, m_SteadyFlicker->getValueAtTime(args.time)));
        pf.flickerSpeed     = std::max(0.1, std::min(5.0, m_FlickerSpeed->getValueAtTime(args.time)));
        pf.agingGrit        = std::max(0.0, std::min(1.0, m_AgingGrit->getValueAtTime(args.time)));
        pf.flickerSeed      = m_FlickerSeed->getValueAtTime(args.time);

        const TubeWeights weights = evaluatePluginWeights(args.time, fps, fade, powerTrack, pf);

        LayoutParams lp;
        lp.frameWidth  = frameW;
        lp.frameHeight = frameH;
        lp.assetWidth  = assets->width;
        lp.assetHeight = assets->height;
        lp.sepWidth    = assets->hasSeparators ? assets->sepWidth : 180;
        lp.sepHeight   = assets->hasSeparators ? assets->sepHeight : assets->height;
        if (m_HasSeparatorSpacing) {
            lp.slotCount        = weights.activeDigitCount;
            lp.slotKinds        = weights.slotKinds;
            lp.separatorSpacing = static_cast<float>(m_SeparatorSpacing->getValueAtTime(args.time));
        } else {
            lp.digitCount = weights.activeDigitCount;
            lp.slotCount  = 0;
        }
        lp.scale = static_cast<float>(m_Scale->getValueAtTime(args.time));
        double posX = 0.5, posY = 0.5;
        m_Position->getValueAtTime(args.time, posX, posY);
        lp.posX    = static_cast<float>(posX);
        lp.posY    = static_cast<float>(posY);
        lp.spacing = static_cast<float>(m_TubeSpacing->getValueAtTime(args.time));

        RenderParams rp;
        rp.width              = frameW;
        rp.height             = frameH;
        rp.layout             = computeDisplayLayout(lp);
        rp.weights            = weights;

        rp.frame.enabled        = m_FrameShow->getValueAtTime(args.time);
        if (rp.frame.enabled) {
            rp.frame.windowHeight   = static_cast<float>(m_FrameWinHeight->getValueAtTime(args.time));
            rp.frame.windowWidthPad = static_cast<float>(m_FrameWinWidthPad->getValueAtTime(args.time));
            rp.frame.windowYOffset  = static_cast<float>(m_FrameYOffset->getValueAtTime(args.time));
            rp.frame.frameScale     = static_cast<float>(m_FrameScale->getValueAtTime(args.time));
            rp.frame.cornerRadius   = static_cast<float>(m_FrameCornerRadius->getValueAtTime(args.time));
            rp.frame.showScrews     = m_FrameShowScrews->getValueAtTime(args.time);
            rp.frame.showPointers   = m_FrameShowPointers->getValueAtTime(args.time);
            double mr = 0.38, mg = 0.395, mb = 0.405;
            m_FrameMetalColor->getValueAtTime(args.time, mr, mg, mb);
            rp.frame.metalColorR    = static_cast<float>(mr);
            rp.frame.metalColorG    = static_cast<float>(mg);
            rp.frame.metalColorB    = static_cast<float>(mb);
            rp.frame.bezelOpacity   = static_cast<float>(m_FrameBezelOpacity->getValueAtTime(args.time));
            rp.frame.crinkleAmount  = static_cast<float>(m_FrameCrinkle->getValueAtTime(args.time));
            rp.frame.bevelHighlight = static_cast<float>(m_FrameBevelHi->getValueAtTime(args.time));
            rp.frame.bevelShadow    = static_cast<float>(m_FrameBevelSh->getValueAtTime(args.time));
            rp.frame.edgeWear       = static_cast<float>(m_FrameEdgeWear->getValueAtTime(args.time));
            rp.frame.glassGlare     = static_cast<float>(m_FrameGlassGlare->getValueAtTime(args.time));
            rp.frame.cavityOpacity  = static_cast<float>(m_FrameCavityOpacity->getValueAtTime(args.time));
            rp.frame.innerShadow    = static_cast<float>(m_FrameInnerShadow->getValueAtTime(args.time));
            rp.frame.outerShadow    = static_cast<float>(m_FrameOuterShadow->getValueAtTime(args.time));
            rp.frame.padTop         = static_cast<float>(m_FramePadTop->getValueAtTime(args.time));
            rp.frame.padBottom      = static_cast<float>(m_FramePadBottom->getValueAtTime(args.time));
            rp.frame.padLeft        = static_cast<float>(m_FramePadLeft->getValueAtTime(args.time));
            rp.frame.padRight       = static_cast<float>(m_FramePadRight->getValueAtTime(args.time));
            rp.frame.bevelWidth     = static_cast<float>(m_FrameBevelWidth->getValueAtTime(args.time));
            rp.frame.screwSize      = static_cast<float>(m_FrameScrewSize->getValueAtTime(args.time));
            rp.frame.screwOffset    = static_cast<float>(m_FrameScrewOffset->getValueAtTime(args.time));
            rp.frame.pointerSize    = static_cast<float>(m_FramePointerSize->getValueAtTime(args.time));

            try {
                m_LabelText->getValueAtTime(args.time, rp.frame.labelText);
            } catch (...) {
                rp.frame.labelText.clear();
            }
            if (!rp.frame.labelText.empty()) {
                int fontIdx = 0;
                m_LabelFont->getValueAtTime(args.time, fontIdx);
                rp.frame.labelFontPreset = std::max(0, std::min(kNumLabelFontPresets - 1, fontIdx));
                if (rp.frame.labelFontPreset == kLabelFontPresetCustom) {
                    try {
                        m_LabelCustomFont->getValueAtTime(args.time, rp.frame.labelCustomFont);
                    } catch (...) {
                        rp.frame.labelCustomFont.clear();
                    }
                }
                rp.frame.labelSize     = static_cast<float>(m_LabelSize->getValueAtTime(args.time));
                rp.frame.labelTracking = static_cast<float>(m_LabelTracking->getValueAtTime(args.time));
                int anchorIdx = 0;
                m_LabelAnchor->getValueAtTime(args.time, anchorIdx);
                rp.frame.labelAnchor   = static_cast<LabelAnchor>(std::max(0, std::min(4, anchorIdx)));
                rp.frame.labelOffsetX  = static_cast<float>(m_LabelOffsetX->getValueAtTime(args.time));
                rp.frame.labelOffsetY  = static_cast<float>(m_LabelOffsetY->getValueAtTime(args.time));
                int appIdx = 0;
                m_LabelAppearance->getValueAtTime(args.time, appIdx);
                rp.frame.labelAppearance = static_cast<LabelAppearance>(std::max(0, std::min(3, appIdx)));
                rp.frame.labelDepth    = static_cast<float>(m_LabelDepth->getValueAtTime(args.time));
                double lr = 0.90, lg = 0.87, lb = 0.78;
                m_LabelColor->getValueAtTime(args.time, lr, lg, lb);
                rp.frame.labelColorR   = static_cast<float>(lr);
                rp.frame.labelColorG   = static_cast<float>(lg);
                rp.frame.labelColorB   = static_cast<float>(lb);
            }
        }

        rp.filamentBrightness = static_cast<float>(std::max(0.0, m_Brightness->getValueAtTime(args.time)));
        rp.tubeAmbient        = static_cast<float>(std::max(0.0, m_Ambient->getValueAtTime(args.time)));
        rp.glowIntensity      = static_cast<float>(std::max(0.0, m_Glow->getValueAtTime(args.time)));

        int csIdx = 0;
        m_ColorSpace->getValueAtTime(args.time, csIdx);
        rp.colorSpace      = static_cast<OutputColorSpace>(std::max(0, std::min(5, csIdx)));
        rp.compositeOverBg = compositeOver && (src != nullptr);

        NixieImageProcessor processor(*this);
        processor.setAssets(assets);
        processor.setDstImg(dst.get());
        processor.setSrcImg(src.get());
        processor.setGPURenderArgs(args);
        processor.setRenderWindow(clampedWindow);
        processor.setRenderParams(rp);
        processor.process();
    }

protected:
    void updateFrameVisibility() {
        const bool show = m_FrameShow->getValue();
        const bool screws = show && m_FrameShowScrews->getValue();
        const bool ptrs = show && m_FrameShowPointers->getValue();
        int fontIdx = 0;
        m_LabelFont->getValue(fontIdx);
        const bool customFont = show && (fontIdx == kLabelFontPresetCustom);
        int appIdx = 0;
        m_LabelAppearance->getValue(appIdx);
        const bool showLabelColor = show && (appIdx == 1 || appIdx == 3);

        auto setVis = [](OFX::Param* p, bool visible) {
            if (!p) return;
            p->setIsSecret(!visible);
            p->setEnabled(visible);
        };

        setVis(m_FrameWinHeight, show);
        setVis(m_FrameWinWidthPad, show);
        setVis(m_FrameYOffset, show);
        setVis(m_FrameScale, show);
        setVis(m_FrameCornerRadius, show);
        setVis(m_FrameShowScrews, show);
        setVis(m_FrameShowPointers, show);
        setVis(m_FrameMetalColor, show);
        setVis(m_FrameBezelOpacity, show);
        setVis(m_FrameCrinkle, show);
        setVis(m_FrameBevelHi, show);
        setVis(m_FrameBevelSh, show);
        setVis(m_FrameEdgeWear, show);
        setVis(m_FrameGlassGlare, show);
        setVis(m_FrameCavityOpacity, show);
        setVis(m_FrameInnerShadow, show);
        setVis(m_FrameOuterShadow, show);
        setVis(m_FramePadTop, show);
        setVis(m_FramePadBottom, show);
        setVis(m_FramePadLeft, show);
        setVis(m_FramePadRight, show);
        setVis(m_FrameBevelWidth, show);
        setVis(m_FrameScrewSize, screws);
        setVis(m_FrameScrewOffset, screws);
        setVis(m_FramePointerSize, ptrs);

        if (m_GrpFrameLabel) m_GrpFrameLabel->setIsSecret(!show);
        setVis(m_LabelText, show);
        setVis(m_LabelFont, show);
        setVis(m_LabelCustomFont, customFont);
        setVis(m_LabelSize, show);
        setVis(m_LabelTracking, show);
        setVis(m_LabelAnchor, show);
        setVis(m_LabelOffsetX, show);
        setVis(m_LabelOffsetY, show);
        setVis(m_LabelAppearance, show);
        setVis(m_LabelDepth, show);
        setVis(m_LabelColor, showLabelColor);
    }

    virtual TubeWeights evaluatePluginWeights(double time,
                                              double fps,
                                              const FadeSettings& fade,
                                              const ParamTrack& powerTrack,
                                              const PowerFlickerConfig& powerFlicker) = 0;

    bool m_HasSeparatorSpacing = false;

    OFX::Clip* m_DstClip = nullptr;
    OFX::Clip* m_SrcClip = nullptr;

    OFX::BooleanParam*  m_LeadingZeros = nullptr;
    OFX::BooleanParam*  m_DisplayPower = nullptr;

    OFX::ChoiceParam*   m_FadeUnits = nullptr;
    OFX::DoubleParam*   m_FadeDuration = nullptr;
    OFX::ChoiceParam*   m_FadeCurve = nullptr;
    OFX::ChoiceParam*   m_FadeAlignment = nullptr;

    OFX::DoubleParam*   m_WarmupDuration = nullptr;
    OFX::DoubleParam*   m_CooldownDuration = nullptr;
    OFX::DoubleParam*   m_TubeStagger = nullptr;
    OFX::ChoiceParam*   m_StaggerOrder = nullptr;
    OFX::DoubleParam*   m_IgnitionSputter = nullptr;
    OFX::DoubleParam*   m_SteadyFlicker = nullptr;
    OFX::DoubleParam*   m_FlickerSpeed = nullptr;
    OFX::DoubleParam*   m_AgingGrit = nullptr;
    OFX::IntParam*      m_FlickerSeed = nullptr;

    OFX::DoubleParam*   m_Scale = nullptr;
    OFX::Double2DParam* m_Position = nullptr;
    OFX::DoubleParam*   m_TubeSpacing = nullptr;
    OFX::DoubleParam*   m_SeparatorSpacing = nullptr;

    OFX::ChoiceParam*   m_ColorSpace = nullptr;
    OFX::DoubleParam*   m_Brightness = nullptr;
    OFX::DoubleParam*   m_Ambient = nullptr;
    OFX::DoubleParam*   m_Glow = nullptr;
    OFX::BooleanParam*  m_CompositeOver = nullptr;

    OFX::BooleanParam*  m_FrameShow = nullptr;
    OFX::DoubleParam*   m_FrameWinHeight = nullptr;
    OFX::DoubleParam*   m_FrameWinWidthPad = nullptr;
    OFX::DoubleParam*   m_FrameYOffset = nullptr;
    OFX::DoubleParam*   m_FrameScale = nullptr;
    OFX::DoubleParam*   m_FrameCornerRadius = nullptr;
    OFX::BooleanParam*  m_FrameShowScrews = nullptr;
    OFX::BooleanParam*  m_FrameShowPointers = nullptr;
    OFX::RGBParam*      m_FrameMetalColor = nullptr;
    OFX::DoubleParam*   m_FrameBezelOpacity = nullptr;
    OFX::DoubleParam*   m_FrameCrinkle = nullptr;
    OFX::DoubleParam*   m_FrameBevelHi = nullptr;
    OFX::DoubleParam*   m_FrameBevelSh = nullptr;
    OFX::DoubleParam*   m_FrameEdgeWear = nullptr;
    OFX::DoubleParam*   m_FrameGlassGlare = nullptr;
    OFX::DoubleParam*   m_FrameCavityOpacity = nullptr;
    OFX::DoubleParam*   m_FrameInnerShadow = nullptr;
    OFX::DoubleParam*   m_FrameOuterShadow = nullptr;
    OFX::DoubleParam*   m_FramePadTop = nullptr;
    OFX::DoubleParam*   m_FramePadBottom = nullptr;
    OFX::DoubleParam*   m_FramePadLeft = nullptr;
    OFX::DoubleParam*   m_FramePadRight = nullptr;
    OFX::DoubleParam*   m_FrameBevelWidth = nullptr;
    OFX::DoubleParam*   m_FrameScrewSize = nullptr;
    OFX::DoubleParam*   m_FrameScrewOffset = nullptr;
    OFX::DoubleParam*   m_FramePointerSize = nullptr;

    OFX::GroupParam*    m_GrpFrameLabel = nullptr;
    OFX::StringParam*   m_LabelText = nullptr;
    OFX::ChoiceParam*   m_LabelFont = nullptr;
    OFX::StringParam*   m_LabelCustomFont = nullptr;
    OFX::DoubleParam*   m_LabelSize = nullptr;
    OFX::DoubleParam*   m_LabelTracking = nullptr;
    OFX::ChoiceParam*   m_LabelAnchor = nullptr;
    OFX::DoubleParam*   m_LabelOffsetX = nullptr;
    OFX::DoubleParam*   m_LabelOffsetY = nullptr;
    OFX::ChoiceParam*   m_LabelAppearance = nullptr;
    OFX::DoubleParam*   m_LabelDepth = nullptr;
    OFX::RGBParam*      m_LabelColor = nullptr;

    OFX::StringParam*   m_CustomAssets = nullptr;
};

// ============================================================================
// 1. Nixie Tube Plugin (Counter / Manual / Per-Digit)
// ============================================================================

class NixieTubePlugin : public NixieBasePlugin {
public:
    explicit NixieTubePlugin(OfxImageEffectHandle handle)
        : NixieBasePlugin(handle, false) {
        m_Mode           = fetchChoiceParam(kParamMode);
        m_DigitCount     = fetchIntParam(kParamDigitCount);

        m_GrpManual      = fetchGroupParam(kParamGroupManual);
        m_Value          = fetchIntParam(kParamValue);
        m_StepKeyframes  = fetchBooleanParam(kParamStepKeyframes);

        m_GrpCounter     = fetchGroupParam(kParamGroupCounter);
        m_StartValue     = fetchIntParam(kParamStartValue);
        m_Rate           = fetchDoubleParam(kParamRate);
        m_StartFrame     = fetchIntParam(kParamStartFrame);
        m_UseStopValue   = fetchBooleanParam(kParamUseStopValue);
        m_StopValue      = fetchIntParam(kParamStopValue);

        m_GrpPerDigit    = fetchGroupParam(kParamGroupPerDigit);
        for (int i = 0; i < kMaxDigits; ++i) {
            m_PerDigit[i] = fetchChoiceParam(digitParamName(i + 1));
        }
        m_PerDigitStep   = fetchBooleanParam(kParamPerDigitStep);

        updateParamVisibility();
    }

    void changedParam(const OFX::InstanceChangedArgs& args, const std::string& paramName) override {
        NixieBasePlugin::changedParam(args, paramName);
        if (paramName == kParamMode ||
            paramName == kParamDigitCount ||
            paramName == kParamUseStopValue) {
            updateParamVisibility();
        }
    }

protected:
    TubeWeights evaluatePluginWeights(double time,
                                      double fps,
                                      const FadeSettings& fade,
                                      const ParamTrack& powerTrack,
                                      const PowerFlickerConfig& powerFlicker) override {
        AnimationConfig anim;
        int modeIdx = 0;
        m_Mode->getValueAtTime(time, modeIdx);
        anim.mode = static_cast<DriveMode>(std::max(0, std::min(2, modeIdx)));
        anim.digitCount = std::max(1, std::min(kMaxDigits, m_DigitCount->getValueAtTime(time)));
        anim.leadingZeros = m_LeadingZeros->getValueAtTime(time);

        anim.stepAtKeyframes = (anim.mode == DriveMode::PerDigit)
                                   ? m_PerDigitStep->getValueAtTime(time)
                                   : m_StepKeyframes->getValueAtTime(time);

        anim.fadeUnits     = fade.units;
        anim.fadeDuration  = fade.duration;
        anim.fadeCurve     = fade.curve;
        anim.fadeAlignment = fade.alignment;
        anim.powerTrack    = powerTrack;
        anim.powerFlicker  = powerFlicker;

        if (anim.mode == DriveMode::Manual) {
            anim.manualValueTrack = buildParamTrack<int>(
                m_Value, time, [](int v) -> double { return static_cast<double>(v); });
        } else if (anim.mode == DriveMode::Counter) {
            anim.counterStartValue   = m_StartValue->getValueAtTime(time);
            anim.counterRatePerSec   = m_Rate->getValueAtTime(time);
            anim.counterStartFrame   = static_cast<double>(m_StartFrame->getValueAtTime(time));
            anim.counterUseStopValue = m_UseStopValue->getValueAtTime(time);
            anim.counterStopValue    = m_StopValue->getValueAtTime(time);
            auto rateTrack = buildParamTrack<double>(m_Rate, time, [](double v) { return v; });
            const double rateAtStart = m_Rate->getValueAtTime(anim.counterStartFrame);
            if (!rateTrack.keyframes.empty() || std::abs(rateAtStart - anim.counterRatePerSec) > 1e-9) {
                anim.counterRateTrack = std::move(rateTrack);
            }
        } else {
            for (int i = 0; i < anim.digitCount; ++i) {
                anim.perDigitTracks[i] = buildParamTrack<int>(
                    m_PerDigit[i], time, [](int choice) -> double { return static_cast<double>(choice - 1); });
            }
        }

        return DigitAnimator::evaluateWeights(anim, time, fps);
    }

private:
    void updateParamVisibility() {
        int modeIdx = 0;
        m_Mode->getValue(modeIdx);
        const auto mode = static_cast<DriveMode>(std::max(0, std::min(2, modeIdx)));
        const int nDigits = std::max(1, std::min(kMaxDigits, m_DigitCount->getValue()));
        const bool useStop = m_UseStopValue->getValue();

        const bool isManual   = (mode == DriveMode::Manual);
        const bool isCounter  = (mode == DriveMode::Counter);
        const bool isPerDigit = (mode == DriveMode::PerDigit);

        m_LeadingZeros->setIsSecret(isPerDigit);
        m_LeadingZeros->setEnabled(!isPerDigit);

        m_GrpManual->setIsSecret(!isManual);
        m_Value->setIsSecret(!isManual);
        m_Value->setEnabled(isManual);
        m_StepKeyframes->setIsSecret(!isManual);
        m_StepKeyframes->setEnabled(isManual);

        m_GrpCounter->setIsSecret(!isCounter);
        m_StartValue->setIsSecret(!isCounter);
        m_StartValue->setEnabled(isCounter);
        m_Rate->setIsSecret(!isCounter);
        m_Rate->setEnabled(isCounter);
        m_StartFrame->setIsSecret(!isCounter);
        m_StartFrame->setEnabled(isCounter);
        m_UseStopValue->setIsSecret(!isCounter);
        m_UseStopValue->setEnabled(isCounter);
        m_StopValue->setIsSecret(!isCounter);
        m_StopValue->setEnabled(isCounter && useStop);

        m_GrpPerDigit->setIsSecret(!isPerDigit);
        m_PerDigitStep->setIsSecret(!isPerDigit);
        m_PerDigitStep->setEnabled(isPerDigit);
        for (int i = 0; i < kMaxDigits; ++i) {
            const bool show = isPerDigit && (i < nDigits);
            m_PerDigit[i]->setIsSecret(!show);
            m_PerDigit[i]->setEnabled(show);
        }
    }

    OFX::ChoiceParam*  m_Mode = nullptr;
    OFX::IntParam*     m_DigitCount = nullptr;

    OFX::GroupParam*   m_GrpManual = nullptr;
    OFX::IntParam*     m_Value = nullptr;
    OFX::BooleanParam* m_StepKeyframes = nullptr;

    OFX::GroupParam*   m_GrpCounter = nullptr;
    OFX::IntParam*     m_StartValue = nullptr;
    OFX::DoubleParam*  m_Rate = nullptr;
    OFX::IntParam*     m_StartFrame = nullptr;
    OFX::BooleanParam* m_UseStopValue = nullptr;
    OFX::IntParam*     m_StopValue = nullptr;

    OFX::GroupParam*   m_GrpPerDigit = nullptr;
    std::array<OFX::ChoiceParam*, kMaxDigits> m_PerDigit{};
    OFX::BooleanParam* m_PerDigitStep = nullptr;
};

// ============================================================================
// 2. Nixie Clock Plugin (Time / Stopwatch / Countdown)
// ============================================================================

class NixieClockPlugin : public NixieBasePlugin {
public:
    explicit NixieClockPlugin(OfxImageEffectHandle handle)
        : NixieBasePlugin(handle, true) {
        m_Hours          = fetchDoubleParam(kParamClockHours);
        m_Minutes        = fetchDoubleParam(kParamClockMinutes);
        m_Seconds        = fetchDoubleParam(kParamClockSeconds);
        m_Milliseconds   = fetchDoubleParam(kParamClockMilliseconds);
        m_StepKeyframes  = fetchBooleanParam(kParamStepKeyframes);
        m_AutoTickRate   = fetchDoubleParam(kParamClockAutoTickRate);
        m_TickStartFrame = fetchIntParam(kParamClockTickStartFrame);

        m_ShowHours      = fetchBooleanParam(kParamClockShowHours);
        m_ShowMinutes    = fetchBooleanParam(kParamClockShowMinutes);
        m_ShowSeconds    = fetchBooleanParam(kParamClockShowSeconds);
        m_FracDigits     = fetchIntParam(kParamClockFracDigits);
        m_HoursMode      = fetchChoiceParam(kParamClockHoursMode);
        m_ColonMode      = fetchChoiceParam(kParamClockColonMode);

        updateParamVisibility();
    }

    void changedParam(const OFX::InstanceChangedArgs& args, const std::string& paramName) override {
        NixieBasePlugin::changedParam(args, paramName);
        if (paramName == kParamClockShowHours ||
            paramName == kParamClockShowMinutes ||
            paramName == kParamClockShowSeconds ||
            paramName == kParamClockFracDigits) {
            updateParamVisibility();
        }
    }

protected:
    TubeWeights evaluatePluginWeights(double time,
                                      double fps,
                                      const FadeSettings& fade,
                                      const ParamTrack& powerTrack,
                                      const PowerFlickerConfig& powerFlicker) override {
        ClockConfig cfg;
        cfg.hoursTrack        = buildParamTrack<double>(m_Hours, time, [](double v) { return v; });
        cfg.minutesTrack      = buildParamTrack<double>(m_Minutes, time, [](double v) { return v; });
        cfg.secondsTrack      = buildParamTrack<double>(m_Seconds, time, [](double v) { return v; });
        cfg.millisecondsTrack = buildParamTrack<double>(m_Milliseconds, time, [](double v) { return v; });

        cfg.tickStartFrame = static_cast<double>(m_TickStartFrame->getValueAtTime(time));
        const double rateNow = m_AutoTickRate->getValueAtTime(time);
        const double rateStart = m_AutoTickRate->getValueAtTime(cfg.tickStartFrame);
        auto rateTrack = buildParamTrack<double>(m_AutoTickRate, time, [](double v) { return v; });
        if (!rateTrack.keyframes.empty() || std::abs(rateStart - rateNow) > 1e-9) {
            cfg.autoTickRateTrack = std::move(rateTrack);
        } else {
            cfg.autoTickRateTrack = ParamTrack::constant(rateNow);
        }

        cfg.showHours        = m_ShowHours->getValueAtTime(time);
        cfg.showMinutes      = m_ShowMinutes->getValueAtTime(time);
        cfg.showSeconds      = m_ShowSeconds->getValueAtTime(time);
        cfg.fractionalDigits = std::max(0, std::min(3, m_FracDigits->getValueAtTime(time)));

        int hmIdx = 0;
        m_HoursMode->getValueAtTime(time, hmIdx);
        cfg.hoursMode = static_cast<HoursMode>(std::max(0, std::min(2, hmIdx)));

        cfg.leadingZeros = m_LeadingZeros->getValueAtTime(time);

        int cmIdx = 0;
        m_ColonMode->getValueAtTime(time, cmIdx);
        cfg.colonMode = static_cast<ColonMode>(std::max(0, std::min(3, cmIdx)));

        cfg.stepAtKeyframes = m_StepKeyframes->getValueAtTime(time);
        cfg.powerTrack      = powerTrack;
        cfg.powerFlicker    = powerFlicker;
        cfg.fade            = fade;

        return ClockAnimator::evaluateWeights(cfg, time, fps);
    }

private:
    void updateParamVisibility() {
        const bool showH = m_ShowHours->getValue();
        const bool showM = m_ShowMinutes->getValue();
        const bool showS = m_ShowSeconds->getValue();
        const int frac   = std::max(0, std::min(3, m_FracDigits->getValue()));
        const int unitCount = (showH ? 1 : 0) + (showM ? 1 : 0) + (showS ? 1 : 0);
        const bool hasColon = (unitCount >= 2);
        const bool hasAnySep = hasColon || (frac > 0);

        m_HoursMode->setIsSecret(!showH);
        m_HoursMode->setEnabled(showH);

        m_ColonMode->setIsSecret(!hasColon);
        m_ColonMode->setEnabled(hasColon);

        if (m_SeparatorSpacing) {
            m_SeparatorSpacing->setIsSecret(!hasAnySep);
            m_SeparatorSpacing->setEnabled(hasAnySep);
        }
    }

    OFX::DoubleParam*  m_Hours = nullptr;
    OFX::DoubleParam*  m_Minutes = nullptr;
    OFX::DoubleParam*  m_Seconds = nullptr;
    OFX::DoubleParam*  m_Milliseconds = nullptr;
    OFX::BooleanParam* m_StepKeyframes = nullptr;
    OFX::DoubleParam*  m_AutoTickRate = nullptr;
    OFX::IntParam*     m_TickStartFrame = nullptr;

    OFX::BooleanParam* m_ShowHours = nullptr;
    OFX::BooleanParam* m_ShowMinutes = nullptr;
    OFX::BooleanParam* m_ShowSeconds = nullptr;
    OFX::IntParam*     m_FracDigits = nullptr;
    OFX::ChoiceParam*  m_HoursMode = nullptr;
    OFX::ChoiceParam*  m_ColonMode = nullptr;
};

// ============================================================================
// 3. Nixie Date Plugin (Gregorian Calendar)
// ============================================================================

class NixieDatePlugin : public NixieBasePlugin {
public:
    explicit NixieDatePlugin(OfxImageEffectHandle handle)
        : NixieBasePlugin(handle, true) {
        m_Year          = fetchDoubleParam(kParamDateYear);
        m_Month         = fetchDoubleParam(kParamDateMonth);
        m_Day           = fetchDoubleParam(kParamDateDay);
        m_StepKeyframes = fetchBooleanParam(kParamStepKeyframes);

        m_ShowYear      = fetchBooleanParam(kParamDateShowYear);
        m_ShowMonth     = fetchBooleanParam(kParamDateShowMonth);
        m_ShowDay       = fetchBooleanParam(kParamDateShowDay);
        m_DateOrder     = fetchChoiceParam(kParamDateOrder);
        m_YearFormat    = fetchChoiceParam(kParamDateYearFormat);
        m_Separator     = fetchChoiceParam(kParamDateSeparator);

        updateParamVisibility();
    }

    void changedParam(const OFX::InstanceChangedArgs& args, const std::string& paramName) override {
        NixieBasePlugin::changedParam(args, paramName);
        if (paramName == kParamDateShowYear ||
            paramName == kParamDateShowMonth ||
            paramName == kParamDateShowDay) {
            updateParamVisibility();
        }
    }

protected:
    TubeWeights evaluatePluginWeights(double time,
                                      double fps,
                                      const FadeSettings& fade,
                                      const ParamTrack& powerTrack,
                                      const PowerFlickerConfig& powerFlicker) override {
        DateConfig cfg;
        cfg.yearTrack       = buildParamTrack<double>(m_Year, time, [](double v) { return v; });
        cfg.monthTrack      = buildParamTrack<double>(m_Month, time, [](double v) { return v; });
        cfg.dayTrack        = buildParamTrack<double>(m_Day, time, [](double v) { return v; });
        cfg.stepAtKeyframes = m_StepKeyframes->getValueAtTime(time);

        cfg.showYear  = m_ShowYear->getValueAtTime(time);
        cfg.showMonth = m_ShowMonth->getValueAtTime(time);
        cfg.showDay   = m_ShowDay->getValueAtTime(time);

        int ordIdx = 0;
        m_DateOrder->getValueAtTime(time, ordIdx);
        cfg.order = static_cast<DateOrder>(std::max(0, std::min(2, ordIdx)));

        int yfIdx = 0;
        m_YearFormat->getValueAtTime(time, yfIdx);
        cfg.yearFormat = (yfIdx == 1) ? YearFormat::YY : YearFormat::YYYY;

        int sepIdx = 0;
        m_Separator->getValueAtTime(time, sepIdx);
        cfg.separator = static_cast<DateSeparator>(std::max(0, std::min(2, sepIdx)));

        cfg.leadingZeros = m_LeadingZeros->getValueAtTime(time);
        cfg.powerTrack   = powerTrack;
        cfg.powerFlicker = powerFlicker;
        cfg.fade         = fade;

        return DateAnimator::evaluateWeights(cfg, time, fps);
    }

private:
    void updateParamVisibility() {
        const bool showY = m_ShowYear->getValue();
        const bool showM = m_ShowMonth->getValue();
        const bool showD = m_ShowDay->getValue();
        const bool effShowY = showY || (!showM && !showD);
        const int unitCount = (effShowY ? 1 : 0) + (showM ? 1 : 0) + (showD ? 1 : 0);
        const bool multiUnit = (unitCount >= 2);

        m_YearFormat->setIsSecret(!effShowY);
        m_YearFormat->setEnabled(effShowY);

        m_DateOrder->setIsSecret(!multiUnit);
        m_DateOrder->setEnabled(multiUnit);

        m_Separator->setIsSecret(!multiUnit);
        m_Separator->setEnabled(multiUnit);

        if (m_SeparatorSpacing) {
            m_SeparatorSpacing->setIsSecret(!multiUnit);
            m_SeparatorSpacing->setEnabled(multiUnit);
        }
    }

    OFX::DoubleParam*  m_Year = nullptr;
    OFX::DoubleParam*  m_Month = nullptr;
    OFX::DoubleParam*  m_Day = nullptr;
    OFX::BooleanParam* m_StepKeyframes = nullptr;

    OFX::BooleanParam* m_ShowYear = nullptr;
    OFX::BooleanParam* m_ShowMonth = nullptr;
    OFX::BooleanParam* m_ShowDay = nullptr;
    OFX::ChoiceParam*  m_DateOrder = nullptr;
    OFX::ChoiceParam*  m_YearFormat = nullptr;
    OFX::ChoiceParam*  m_Separator = nullptr;
};

// ============================================================================
// Shared Descriptor Helpers
// ============================================================================

void describeEffectMeta(OFX::ImageEffectDescriptor& desc,
                        const char* name,
                        const char* description,
                        OFX::ContextEnum context) {
    desc.setLabels(name, name, name);
    // Match Resolve's Generator bin behavior (empty grouping appears directly under Edit -> Generators),
    // while grouping Filters under Open FX -> Filters -> Nixie.
    desc.setPluginGrouping(context == OFX::eContextGenerator ? "" : kPluginGrouping);
    desc.setPluginDescription(description);

    // DaVinci Resolve only lists an OFX plugin under Edit -> Generators when it registers
    // exclusively as eContextGenerator; registering both contexts on one ID hides it from Generators.
    desc.addSupportedContext(context);
    desc.addSupportedBitDepth(OFX::eBitDepthFloat);

    desc.setSingleInstance(false);
    desc.setHostFrameThreading(false);
    desc.setSupportsMultiResolution(false);
    desc.setSupportsTiles(false);
    desc.setTemporalClipAccess(false);
    desc.setRenderTwiceAlways(false);
    desc.setSupportsMultipleClipPARs(false);
    desc.setNoSpatialAwareness(false);

#ifdef __APPLE__
    desc.setSupportsMetalRender(true);
#endif
}

OFX::PageParamDescriptor* describeClipsAndPage(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    if (context != OFX::eContextGenerator) {
        OFX::ClipDescriptor* srcClip = desc.defineClip(kOfxImageEffectSimpleSourceClipName);
        srcClip->addSupportedComponent(OFX::ePixelComponentRGBA);
        srcClip->setTemporalClipAccess(false);
        srcClip->setSupportsTiles(false);
        srcClip->setIsMask(false);
    }

    OFX::ClipDescriptor* dstClip = desc.defineClip(kOfxImageEffectOutputClipName);
    dstClip->addSupportedComponent(OFX::ePixelComponentRGBA);
    dstClip->setSupportsTiles(false);

    return desc.definePageParam("Controls");
}

void describeSharedTailGroups(OFX::ImageEffectDescriptor& desc,
                              OFX::PageParamDescriptor* page,
                              OFX::ContextEnum context,
                              bool includeSeparatorSpacing) {
    // Animation Group
    OFX::GroupParamDescriptor* grpAnim = desc.defineGroupParam(kParamGroupAnimation);
    grpAnim->setLabels("Cross-Fade Animation", "Cross-Fade Animation", "Cross-Fade Animation");
    grpAnim->setOpen(true);

    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamFadeUnits);
        p->setLabels("Fade Units", "Fade Units", "Fade Units");
        p->setHint("Specify cross-fade duration in frames or seconds");
        p->appendOption("Frames");
        p->appendOption("Seconds");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpAnim);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFadeDuration);
        p->setLabels("Fade Duration", "Fade Duration", "Fade Duration");
        p->setHint("Cross-fade duration in the selected units (0 = instant snap)");
        p->setDefault(6.0);
        p->setRange(0.0, 1200.0);
        p->setDisplayRange(0.0, 60.0);
        p->setIncrement(0.5);
        p->setAnimates(true);
        p->setParent(*grpAnim);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamFadeCurve);
        p->setLabels("Fade Curve", "Fade Curve", "Fade Curve");
        p->setHint("Transition curve shape for digit ignition and decay");
        p->appendOption("Linear");
        p->appendOption("Smoothstep");
        p->appendOption("Physical Nixie");
        p->setDefault(2);
        p->setAnimates(false);
        p->setParent(*grpAnim);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamFadeAlignment);
        p->setLabels("Fade Alignment", "Fade Alignment", "Fade Alignment");
        p->setHint("When the cross-fade occurs relative to a keyframe or tick");
        p->appendOption("Finish at Change");
        p->appendOption("Centered");
        p->appendOption("Start at Change");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpAnim);
        page->addChild(*p);
    }

    // Power & Flicker Group (collapsible, default closed)
    OFX::GroupParamDescriptor* grpPF = desc.defineGroupParam(kParamGroupPowerFlicker);
    grpPF->setLabels("Power & Flicker", "Power & Flicker", "Power & Flicker");
    grpPF->setOpen(false);

    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamWarmupDuration);
        p->setLabels("Warmup Duration", "Warmup Duration", "Warmup Duration");
        p->setHint("Cold-cathode power-on warmup duration in the selected Fade Units (0 = instant on)");
        p->setDefault(12.0);
        p->setRange(0.0, 1200.0);
        p->setDisplayRange(0.0, 120.0);
        p->setIncrement(0.5);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamCooldownDuration);
        p->setLabels("Cooldown Duration", "Cooldown Duration", "Cooldown Duration");
        p->setHint("Exponential capacitor-discharge cooldown duration on power-off in the selected Fade Units (0 = instant off)");
        p->setDefault(18.0);
        p->setRange(0.0, 1200.0);
        p->setDisplayRange(0.0, 120.0);
        p->setIncrement(0.5);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamTubeStagger);
        p->setLabels("Tube Stagger", "Tube Stagger", "Tube Stagger");
        p->setHint("Per-tube ignition/extinguish timing offset span in the selected Fade Units (0 = unison)");
        p->setDefault(4.0);
        p->setRange(0.0, 600.0);
        p->setDisplayRange(0.0, 60.0);
        p->setIncrement(0.5);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamStaggerOrder);
        p->setLabels("Stagger Order", "Stagger Order", "Stagger Order");
        p->setHint("Order in which tubes strike and extinguish across the Tube Stagger span");
        p->appendOption("Random Breakdown");
        p->appendOption("Left to Right");
        p->appendOption("Right to Left");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamIgnitionSputter);
        p->setLabels("Ignition Sputter", "Ignition Sputter", "Ignition Sputter");
        p->setHint("Cold-cathode strike micro-flicker and brief ionization overshoot confined to warmup (0 = smooth monotonic rise)");
        p->setDefault(0.35);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamSteadyFlicker);
        p->setLabels("Steady Flicker", "Steady Flicker", "Steady Flicker");
        p->setHint("Continuous deterministic plasma shimmer / mains ripple on lit tubes (0 = rock steady)");
        p->setDefault(0.0);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFlickerSpeed);
        p->setLabels("Flicker Speed", "Flicker Speed", "Flicker Speed");
        p->setHint("Speed multiplier for steady plasma shimmer and aging grit cadence");
        p->setDefault(1.0);
        p->setRange(0.05, 10.0);
        p->setDisplayRange(0.1, 5.0);
        p->setIncrement(0.05);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamAgingGrit);
        p->setLabels("Aging Grit", "Aging Grit", "Aging Grit");
        p->setHint("Occasional brief per-tube voltage micro-dips for vintage cathode character");
        p->setDefault(0.0);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }
    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamFlickerSeed);
        p->setLabels("Flicker Seed", "Flicker Seed", "Flicker Seed");
        p->setHint("Deterministic random seed for Random Breakdown stagger and per-tube flicker patterns");
        p->setDefault(1);
        p->setRange(0, 99999);
        p->setDisplayRange(0, 1000);
        p->setAnimates(true);
        p->setParent(*grpPF);
        page->addChild(*p);
    }

    // Layout Group
    OFX::GroupParamDescriptor* grpLayout = desc.defineGroupParam(kParamGroupLayout);
    grpLayout->setLabels("Layout", "Layout", "Layout");
    grpLayout->setOpen(true);

    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamScale);
        p->setLabels("Scale", "Scale", "Scale");
        p->setHint("Tube height as a fraction of frame height");
        p->setDefault(0.5);
        p->setRange(0.02, 8.0);
        p->setDisplayRange(0.05, 2.5);
        p->setIncrement(0.01);
        p->setAnimates(true);
        p->setParent(*grpLayout);
        page->addChild(*p);
    }
    {
        OFX::Double2DParamDescriptor* p = desc.defineDouble2DParam(kParamPosition);
        p->setLabels("Position", "Position", "Position");
        p->setHint("Normalized display center (0.5, 0.5 is frame center)");
        p->setDefault(0.5, 0.5);
        p->setRange(-2.0, -2.0, 3.0, 3.0);
        p->setDisplayRange(0.0, 0.0, 1.0, 1.0);
        p->setIncrement(0.01);
        p->setAnimates(true);
        p->setParent(*grpLayout);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamTubeSpacing);
        p->setLabels("Tube Spacing", "Tube Spacing", "Tube Spacing");
        p->setHint("Horizontal gap between adjacent digit tubes as a fraction of tube width");
        p->setDefault(0.05);
        p->setRange(-1.0, 5.0);
        p->setDisplayRange(-0.4, 1.0);
        p->setIncrement(0.01);
        p->setAnimates(true);
        p->setParent(*grpLayout);
        page->addChild(*p);
    }
    if (includeSeparatorSpacing) {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamSeparatorSpacing);
        p->setLabels("Separator Spacing", "Separator Spacing", "Separator Spacing");
        p->setHint("Horizontal padding around colon/decimal separator bulbs (or width of space gaps) as a fraction of tube width");
        p->setDefault(0.05);
        p->setRange(-1.0, 5.0);
        p->setDisplayRange(-0.4, 1.0);
        p->setIncrement(0.01);
        p->setAnimates(true);
        p->setParent(*grpLayout);
        page->addChild(*p);
    }

    // Look & Color Group
    OFX::GroupParamDescriptor* grpLook = desc.defineGroupParam(kParamGroupLook);
    grpLook->setLabels("Look & Color", "Look & Color", "Look & Color");
    grpLook->setOpen(true);

    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamColorSpace);
        p->setLabels("Output Color Space", "Output Color Space", "Output Color Space");
        p->setHint("Display-referred modes apply AgX highlight roll-off; scene-referred modes preserve full linear/log HDR");
        p->appendOption("Rec.709 (Gamma 2.4)");
        p->appendOption("sRGB");
        p->appendOption("Linear Rec.709");
        p->appendOption("DaVinci Wide Gamut / Intermediate");
        p->appendOption("ACEScg");
        p->appendOption("ACEScct");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpLook);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamBrightness);
        p->setLabels("Filament Brightness", "Filament Brightness", "Filament Brightness");
        p->setHint("Gain applied to the additive neon filament emission");
        p->setDefault(1.0);
        p->setRange(0.0, 20.0);
        p->setDisplayRange(0.0, 5.0);
        p->setIncrement(0.05);
        p->setAnimates(true);
        p->setParent(*grpLook);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamAmbient);
        p->setLabels("Tube Ambient", "Tube Ambient", "Tube Ambient");
        p->setHint("Gain applied to the unlit tube glass and base body");
        p->setDefault(1.0);
        p->setRange(0.0, 20.0);
        p->setDisplayRange(0.0, 5.0);
        p->setIncrement(0.05);
        p->setAnimates(true);
        p->setParent(*grpLook);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamGlow);
        p->setLabels("Glow / Bloom", "Glow / Bloom", "Glow / Bloom");
        p->setHint("Soft linear HDR halo computed before tone-mapping (0 disables bloom pass)");
        p->setDefault(0.25);
        p->setRange(0.0, 10.0);
        p->setDisplayRange(0.0, 3.0);
        p->setIncrement(0.05);
        p->setAnimates(true);
        p->setParent(*grpLook);
        page->addChild(*p);
    }
    if (context != OFX::eContextGenerator) {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamCompositeOver);
        p->setLabels("Composite Over Input", "Composite Over Input", "Composite Over Input");
        p->setHint("Premultiplied Over composite onto input video (disable to output tubes with transparent alpha)");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpLook);
        page->addChild(*p);
    }

    // Metal Frame Group (matching Retro Rotary Counter/Clock/Date built-in cast-metal bezel)
    OFX::GroupParamDescriptor* grpFrame = desc.defineGroupParam(kParamGroupMetalFrame);
    grpFrame->setLabels("Metal Frame", "Metal Frame", "Metal Frame");
    grpFrame->setOpen(true);

    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamFrameShow);
        p->setLabels("Show Metal Frame", "Show Metal Frame", "Show Metal Frame");
        p->setHint("Render an auto-fitting 1950s/60s cast-metal instrument bezel around the active tubes");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameWinHeight);
        p->setLabels("Window Height", "Window Height", "Window Height");
        p->setHint("Vertical cutout height multiplier (1.0 frames the full Nixie tube height; lower values crop tube pins/dome)");
        p->setDefault(1.0);
        p->setRange(0.05, 6.0);
        p->setDisplayRange(0.1, 3.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameWinWidthPad);
        p->setLabels("Window Width Trim", "Window Width Trim", "Window Width Trim");
        p->setHint("Nudges horizontal breathing room around the auto-fitted tubes");
        p->setDefault(0.0);
        p->setRange(-1.0, 3.0);
        p->setDisplayRange(-0.4, 0.8);
        p->setIncrement(0.01);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameYOffset);
        p->setLabels("Frame Y Offset", "Frame Y Offset", "Frame Y Offset");
        p->setHint("Vertical offset of the metal frame relative to the tubes (fraction of tube height; positive moves up)");
        p->setDefault(0.0);
        p->setRange(-3.0, 3.0);
        p->setDisplayRange(-1.0, 1.0);
        p->setIncrement(0.01);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameScale);
        p->setLabels("Frame Scale", "Frame Scale", "Frame Scale");
        p->setHint("Master thickness scale for flanges, bevels, corner screws, drop shadow, and cast-metal grain");
        p->setDefault(1.0);
        p->setRange(0.05, 6.0);
        p->setDisplayRange(0.2, 3.5);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameCornerRadius);
        p->setLabels("Corner Radius", "Corner Radius", "Corner Radius");
        p->setHint("Die-cast corner rounding for outer bezel and inner cutout");
        p->setDefault(0.10);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 0.5);
        p->setIncrement(0.005);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamFrameShowScrews);
        p->setLabels("Show Corner Screws", "Show Corner Screws", "Show Corner Screws");
        p->setHint("Render four circular slotted steel machine screws at the bezel corners");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamFrameShowPointers);
        p->setLabels("Show Index Pointers", "Show Index Pointers", "Show Index Pointers");
        p->setHint("Render red enamel side alignment triangles inside the window edges");
        p->setDefault(false);
        p->setAnimates(false);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::RGBParamDescriptor* p = desc.defineRGBParam(kParamFrameMetalColor);
        p->setLabels("Metal Color", "Metal Color", "Metal Color");
        p->setHint("Base cast gunmetal enamel color");
        p->setDefault(0.38, 0.395, 0.405);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameBezelOpacity);
        p->setLabels("Bezel Opacity", "Bezel Opacity", "Bezel Opacity");
        p->setHint("Opacity of the cast-metal bezel faceplate (1.0 = solid opaque)");
        p->setDefault(1.0);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameCrinkle);
        p->setLabels("Crinkle Texture", "Crinkle Texture", "Crinkle Texture");
        p->setHint("Hammertone cast-metal crinkle grain intensity");
        p->setDefault(0.25);
        p->setRange(0.0, 1.5);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.01);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameBevelHi);
        p->setLabels("Bevel Highlight", "Bevel Highlight", "Bevel Highlight");
        p->setHint("Directional top-left specular highlight on outer and inner chamfers");
        p->setDefault(0.72);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameBevelSh);
        p->setLabels("Bevel Shadow", "Bevel Shadow", "Bevel Shadow");
        p->setHint("Directional chamfer shading and crevice AO opposite the key light");
        p->setDefault(0.75);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameEdgeWear);
        p->setLabels("Edge Wear", "Edge Wear", "Edge Wear");
        p->setHint("Subtle bare-metal brushed steel wear along outer and inner chamfer ridges");
        p->setDefault(0.35);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameGlassGlare);
        p->setLabels("Glass Glare", "Glass Glare", "Glass Glare");
        p->setHint("Subtle recessed cover-glass studio reflection inside the window cutout (0 = off)");
        p->setDefault(0.12);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameCavityOpacity);
        p->setLabels("Backing Cavity Opacity", "Backing Cavity Opacity", "Backing Cavity Opacity");
        p->setHint("Darkness/opacity of the recessed chassis cavity behind the nixie tubes");
        p->setDefault(1.0);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameInnerShadow);
        p->setLabels("Inner Rim Shadow", "Inner Rim Shadow", "Inner Rim Shadow");
        p->setHint("Overhang shadow cast by the top-left bezel lip onto the tubes and cavity");
        p->setDefault(0.65);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameOuterShadow);
        p->setLabels("Outer Drop Shadow", "Outer Drop Shadow", "Outer Drop Shadow");
        p->setHint("Soft drop shadow cast by the bezel onto background footage");
        p->setDefault(0.75);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.0, 1.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFramePadTop);
        p->setLabels("Top Flange", "Top Flange", "Top Flange");
        p->setHint("Top bezel flange height (expand for a top nameplate label; screws stay corner-locked)");
        p->setDefault(0.070);
        p->setRange(0.0, 1.5);
        p->setDisplayRange(0.0, 0.6);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFramePadBottom);
        p->setLabels("Bottom Flange", "Bottom Flange", "Bottom Flange");
        p->setHint("Bottom bezel flange height (expand for a bottom nameplate label; screws stay corner-locked)");
        p->setDefault(0.070);
        p->setRange(0.0, 1.5);
        p->setDisplayRange(0.0, 0.6);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFramePadLeft);
        p->setLabels("Left Flange", "Left Flange", "Left Flange");
        p->setHint("Left bezel flange width (screws stay corner-locked)");
        p->setDefault(0.082);
        p->setRange(0.0, 1.5);
        p->setDisplayRange(0.0, 0.6);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFramePadRight);
        p->setLabels("Right Flange", "Right Flange", "Right Flange");
        p->setHint("Right bezel flange width (screws stay corner-locked)");
        p->setDefault(0.082);
        p->setRange(0.0, 1.5);
        p->setDisplayRange(0.0, 0.6);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameBevelWidth);
        p->setLabels("Bevel Width", "Bevel Width", "Bevel Width");
        p->setHint("Width of outer and inner 45-degree chamfer bevels");
        p->setDefault(0.012);
        p->setRange(0.0, 0.25);
        p->setDisplayRange(0.0, 0.08);
        p->setIncrement(0.001);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameScrewSize);
        p->setLabels("Screw Size", "Screw Size", "Screw Size");
        p->setHint("Diameter of the four 3D domed slotted corner machine screws");
        p->setDefault(0.040);
        p->setRange(0.002, 0.5);
        p->setDisplayRange(0.005, 0.16);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFrameScrewOffset);
        p->setLabels("Screw Offset", "Screw Offset", "Screw Offset");
        p->setHint("Inset distance from each outer bezel corner to the screw center");
        p->setDefault(0.040);
        p->setRange(0.0, 1.0);
        p->setDisplayRange(0.01, 0.25);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamFramePointerSize);
        p->setLabels("Pointer Size", "Pointer Size", "Pointer Size");
        p->setHint("Size of the optional red side index pointers");
        p->setDefault(0.024);
        p->setRange(0.0, 0.4);
        p->setDisplayRange(0.0, 0.12);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpFrame);
        page->addChild(*p);
    }

    // Frame Label Group (2.5D engraved / embossed / thick-enamel nameplate text on bezel)
    OFX::GroupParamDescriptor* grpLabel = desc.defineGroupParam(kParamGroupFrameLabel);
    grpLabel->setLabels("Frame Label", "Frame Label", "Frame Label");
    grpLabel->setOpen(false);

    {
        OFX::StringParamDescriptor* p = desc.defineStringParam(kParamLabelText);
        p->setLabels("Label Text", "Label Text", "Label Text");
        p->setHint("Optional nameplate text engraved, embossed, or painted onto the cast-metal bezel");
        p->setStringType(OFX::eStringTypeSingleLine);
        p->setDefault("");
        p->setAnimates(false);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamLabelFont);
        p->setLabels("Label Font", "Label Font", "Label Font");
        p->setHint("Instrument nameplate typeface (choose Custom Font Name to enter any installed macOS font)");
        for (int i = 0; i < kNumLabelFontPresets; ++i) {
            p->appendOption(labelFontPresetDisplayName(i));
        }
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::StringParamDescriptor* p = desc.defineStringParam(kParamLabelCustomFont);
        p->setLabels("Custom Font Name", "Custom Font Name", "Custom Font Name");
        p->setHint("Any installed macOS font display or PostScript name (e.g. 'Optima Bold', 'Futura-Medium')");
        p->setStringType(OFX::eStringTypeSingleLine);
        p->setDefault("DINAlternate-Bold");
        p->setAnimates(false);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamLabelSize);
        p->setLabels("Label Size", "Label Size", "Label Size");
        p->setHint("Font size relative to the bezel scale");
        p->setDefault(0.042);
        p->setRange(0.002, 0.8);
        p->setDisplayRange(0.005, 0.30);
        p->setIncrement(0.002);
        p->setAnimates(true);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamLabelTracking);
        p->setLabels("Label Tracking", "Label Tracking", "Label Tracking");
        p->setHint("Horizontal letter spacing multiplier (1.0 = natural font kerning)");
        p->setDefault(1.08);
        p->setRange(0.2, 5.0);
        p->setDisplayRange(0.5, 3.0);
        p->setIncrement(0.02);
        p->setAnimates(true);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamLabelAnchor);
        p->setLabels("Label Position", "Label Position", "Label Position");
        p->setHint("Auto-center the label on the chosen bezel flange (X/Y Offset fine-tunes from that anchor)");
        p->appendOption("Top Flange");
        p->appendOption("Bottom Flange");
        p->appendOption("Left Flange");
        p->appendOption("Right Flange");
        p->appendOption("Free (Center)");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamLabelOffsetX);
        p->setLabels("Label X Offset", "Label X Offset", "Label X Offset");
        p->setHint("Horizontal offset from the selected Label Position anchor");
        p->setDefault(0.0);
        p->setRange(-3.0, 3.0);
        p->setDisplayRange(-0.6, 0.6);
        p->setIncrement(0.005);
        p->setAnimates(true);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamLabelOffsetY);
        p->setLabels("Label Y Offset", "Label Y Offset", "Label Y Offset");
        p->setHint("Vertical offset from the selected Label Position anchor (+ moves up, - moves down)");
        p->setDefault(0.0);
        p->setRange(-3.0, 3.0);
        p->setDisplayRange(-0.6, 0.6);
        p->setIncrement(0.005);
        p->setAnimates(true);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamLabelAppearance);
        p->setLabels("Label Appearance", "Label Appearance", "Label Appearance");
        p->setHint("2.5D surface finish of the bezel label");
        p->appendOption("Engraved (Stamped)");
        p->appendOption("Engraved (Paint-Filled)");
        p->appendOption("Embossed (Raised)");
        p->appendOption("Painted (Thick Enamel)");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamLabelDepth);
        p->setLabels("Label Relief / Thickness", "Label Relief / Thickness", "Label Relief / Thickness");
        p->setHint("Depth of stamped/engraved grooves or thickness of raised metal / enamel paint");
        p->setDefault(0.85);
        p->setRange(0.0, 3.0);
        p->setDisplayRange(0.0, 2.0);
        p->setIncrement(0.05);
        p->setAnimates(true);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }
    {
        OFX::RGBParamDescriptor* p = desc.defineRGBParam(kParamLabelColor);
        p->setLabels("Label Color", "Label Color", "Label Color");
        p->setHint("Enamel paint color for Paint-Filled and Painted appearances");
        p->setDefault(0.90, 0.87, 0.78);
        p->setAnimates(true);
        p->setParent(*grpLabel);
        page->addChild(*p);
    }

    // Assets Group
    OFX::GroupParamDescriptor* grpAssets = desc.defineGroupParam(kParamGroupAssets);
    grpAssets->setLabels("Assets", "Assets", "Assets");
    grpAssets->setOpen(false);

    {
        OFX::StringParamDescriptor* p = desc.defineStringParam(kParamCustomAssets);
        p->setLabels("Custom Asset Folder", "Custom Asset Folder", "Custom Asset Folder");
        p->setHint("Optional directory containing base_off.exr, delta_0..9.exr, and optionally colon_off/delta.exr and decimal_off/delta.exr (leave empty for bundled assets)");
        p->setStringType(OFX::eStringTypeDirectoryPath);
        p->setDefault("");
        p->setAnimates(false);
        p->setParent(*grpAssets);
        page->addChild(*p);
    }
}

void describeTubeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    OFX::PageParamDescriptor* page = describeClipsAndPage(desc, context);

    // 1. Display Group
    OFX::GroupParamDescriptor* grpDisplay = desc.defineGroupParam(kParamGroupDisplay);
    grpDisplay->setLabels("Display", "Display", "Display");
    grpDisplay->setOpen(true);

    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamMode);
        p->setLabels("Mode", "Mode", "Mode");
        p->setHint("How the displayed digits are driven over time");
        p->appendOption("Manual");
        p->appendOption("Counter");
        p->appendOption("Per-Digit");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpDisplay);
        page->addChild(*p);
    }
    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamDigitCount);
        p->setLabels("Digit Count", "Digit Count", "Digit Count");
        p->setHint("Number of nixie tubes displayed horizontally (1 to 12)");
        p->setDefault(4);
        p->setRange(1, kMaxDigits);
        p->setDisplayRange(1, kMaxDigits);
        p->setAnimates(true);
        p->setParent(*grpDisplay);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamLeadingZeros);
        p->setLabels("Leading Zeros", "Leading Zeros", "Leading Zeros");
        p->setHint("Illuminate leading zero tubes instead of leaving them unlit");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpDisplay);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamDisplayPower);
        p->setLabels("Display Power", "Display Power", "Display Power");
        p->setHint("Turn all tube filaments on or off (keyframeable with smooth cross-fade)");
        p->setDefault(true);
        p->setAnimates(true);
        p->setParent(*grpDisplay);
        page->addChild(*p);
    }

    // 2. Manual Group
    OFX::GroupParamDescriptor* grpManual = desc.defineGroupParam(kParamGroupManual);
    grpManual->setLabels("Manual Value", "Manual Value", "Manual Value");
    grpManual->setOpen(true);

    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamValue);
        p->setLabels("Value", "Value", "Value");
        p->setHint("Integer value displayed across the tubes (keyframe to trigger cross-fades)");
        p->setDefault(0);
        p->setRange(0, 999999999);
        p->setDisplayRange(0, 9999);
        p->setAnimates(true);
        p->setParent(*grpManual);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamStepKeyframes);
        p->setLabels("Step at Keyframes", "Step at Keyframes", "Step at Keyframes");
        p->setHint("Hold each keyframe value steady until the next keyframe instead of linearly interpolating");
        p->setDefault(false);
        p->setAnimates(false);
        p->setParent(*grpManual);
        page->addChild(*p);
    }

    // 3. Counter Group
    OFX::GroupParamDescriptor* grpCounter = desc.defineGroupParam(kParamGroupCounter);
    grpCounter->setLabels("Counter", "Counter", "Counter");
    grpCounter->setOpen(true);

    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamStartValue);
        p->setLabels("Start Value", "Start Value", "Start Value");
        p->setHint("Initial integer value at Start Frame");
        p->setDefault(0);
        p->setRange(0, 999999999);
        p->setDisplayRange(0, 9999);
        p->setAnimates(true);
        p->setParent(*grpCounter);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamRate);
        p->setLabels("Rate (per sec)", "Rate (per sec)", "Rate (per sec)");
        p->setHint("Counting speed in units per second (positive counts up, negative counts down; keyframe to ramp or pause)");
        p->setDefault(1.0);
        p->setRange(-10000.0, 10000.0);
        p->setDisplayRange(-60.0, 60.0);
        p->setIncrement(0.1);
        p->setAnimates(true);
        p->setParent(*grpCounter);
        page->addChild(*p);
    }
    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamStartFrame);
        p->setLabels("Start Frame", "Start Frame", "Start Frame");
        p->setHint("Frame at which counting begins (earlier frames hold Start Value)");
        p->setDefault(0);
        p->setRange(-1000000, 1000000);
        p->setDisplayRange(0, 1000);
        p->setAnimates(true);
        p->setParent(*grpCounter);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamUseStopValue);
        p->setLabels("Use Stop Value", "Use Stop Value", "Use Stop Value");
        p->setHint("Clamp counter cleanly at Stop Value");
        p->setDefault(false);
        p->setAnimates(false);
        p->setParent(*grpCounter);
        page->addChild(*p);
    }
    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamStopValue);
        p->setLabels("Stop Value", "Stop Value", "Stop Value");
        p->setHint("Value at which the counter stops when Use Stop Value is enabled");
        p->setDefault(0);
        p->setRange(0, 999999999);
        p->setDisplayRange(0, 9999);
        p->setAnimates(true);
        p->setParent(*grpCounter);
        page->addChild(*p);
    }

    // 4. Per-Digit Group
    OFX::GroupParamDescriptor* grpPerDigit = desc.defineGroupParam(kParamGroupPerDigit);
    grpPerDigit->setLabels("Per-Digit Control", "Per-Digit Control", "Per-Digit Control");
    grpPerDigit->setOpen(true);

    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamPerDigitStep);
        p->setLabels("Step at Keyframes", "Step at Keyframes", "Step at Keyframes");
        p->setHint("Hold each tube's keyframed digit until the next keyframe");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpPerDigit);
        page->addChild(*p);
    }
    for (int i = 0; i < kMaxDigits; ++i) {
        const std::string name = digitParamName(i + 1);
        const std::string label = "Tube " + std::to_string(i + 1);
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(name);
        p->setLabels(label, label, label);
        p->setHint("Digit displayed on tube " + std::to_string(i + 1) + " (left to right)");
        p->appendOption("Off");
        for (int d = 0; d < 10; ++d) {
            p->appendOption(std::to_string(d));
        }
        p->setDefault(1);
        p->setAnimates(true);
        p->setParent(*grpPerDigit);
        page->addChild(*p);
    }

    describeSharedTailGroups(desc, page, context, false);
}

void describeClockInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    OFX::PageParamDescriptor* page = describeClipsAndPage(desc, context);

    // 1. Time Group
    OFX::GroupParamDescriptor* grpTime = desc.defineGroupParam(kParamGroupClockTime);
    grpTime->setLabels("Time", "Time", "Time");
    grpTime->setOpen(true);

    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamClockHours);
        p->setLabels("Hours", "Hours", "Hours");
        p->setHint("Clock hours (keyframe directly for smooth base-60 rollover across minutes and hours)");
        p->setDefault(12.0);
        p->setRange(-100000.0, 100000.0);
        p->setDisplayRange(0.0, 23.0);
        p->setIncrement(1.0);
        p->setAnimates(true);
        p->setParent(*grpTime);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamClockMinutes);
        p->setLabels("Minutes", "Minutes", "Minutes");
        p->setHint("Clock minutes (combines linearly with Hours, Seconds, and Milliseconds)");
        p->setDefault(34.0);
        p->setRange(-100000.0, 100000.0);
        p->setDisplayRange(0.0, 59.0);
        p->setIncrement(1.0);
        p->setAnimates(true);
        p->setParent(*grpTime);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamClockSeconds);
        p->setLabels("Seconds", "Seconds", "Seconds");
        p->setHint("Clock seconds (rolls cleanly across 59 -> 00 forward and backward)");
        p->setDefault(56.0);
        p->setRange(-100000.0, 100000.0);
        p->setDisplayRange(0.0, 59.0);
        p->setIncrement(1.0);
        p->setAnimates(true);
        p->setParent(*grpTime);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamClockMilliseconds);
        p->setLabels("Milliseconds", "Milliseconds", "Milliseconds");
        p->setHint("Sub-second milliseconds (0-999; displayed when Fractional Seconds Digits > 0)");
        p->setDefault(0.0);
        p->setRange(-1000000.0, 1000000.0);
        p->setDisplayRange(0.0, 999.0);
        p->setIncrement(10.0);
        p->setAnimates(true);
        p->setParent(*grpTime);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamStepKeyframes);
        p->setLabels("Step at Keyframes", "Step at Keyframes", "Step at Keyframes");
        p->setHint("Hold each keyframed time steady until the next keyframe instead of counting through intervening seconds");
        p->setDefault(false);
        p->setAnimates(false);
        p->setParent(*grpTime);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamClockAutoTickRate);
        p->setLabels("Auto-Tick Rate", "Auto-Tick Rate", "Auto-Tick Rate");
        p->setHint("Automatic real-time speed multiplier (0 = keyframed only, 1 = real-time clock, -1 = real-time countdown)");
        p->setDefault(0.0);
        p->setRange(-10000.0, 10000.0);
        p->setDisplayRange(-10.0, 10.0);
        p->setIncrement(0.1);
        p->setAnimates(true);
        p->setParent(*grpTime);
        page->addChild(*p);
    }
    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamClockTickStartFrame);
        p->setLabels("Tick Start Frame", "Tick Start Frame", "Tick Start Frame");
        p->setHint("Frame at which Auto-Tick Rate begins advancing (and 1 Hz colon blink phase anchor)");
        p->setDefault(0);
        p->setRange(-1000000, 1000000);
        p->setDisplayRange(0, 1000);
        p->setAnimates(true);
        p->setParent(*grpTime);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamDisplayPower);
        p->setLabels("Display Power", "Display Power", "Display Power");
        p->setHint("Turn all tube and separator filaments on or off (keyframeable with smooth cross-fade)");
        p->setDefault(true);
        p->setAnimates(true);
        p->setParent(*grpTime);
        page->addChild(*p);
    }

    // 2. Display Format Group
    OFX::GroupParamDescriptor* grpFmt = desc.defineGroupParam(kParamGroupClockFormat);
    grpFmt->setLabels("Display Format", "Display Format", "Display Format");
    grpFmt->setOpen(true);

    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamClockShowHours);
        p->setLabels("Show Hours", "Show Hours", "Show Hours");
        p->setHint("Include hours tubes in the display");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamClockShowMinutes);
        p->setLabels("Show Minutes", "Show Minutes", "Show Minutes");
        p->setHint("Include minutes tubes in the display");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamClockShowSeconds);
        p->setLabels("Show Seconds", "Show Seconds", "Show Seconds");
        p->setHint("Include seconds tubes in the display");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::IntParamDescriptor* p = desc.defineIntParam(kParamClockFracDigits);
        p->setLabels("Fractional Seconds Digits", "Fractional Seconds Digits", "Fractional Seconds Digits");
        p->setHint("Number of sub-second digits after the NE-2 decimal bulb (0 = none, 1 = tenths, 2 = hundredths, 3 = ms)");
        p->setDefault(0);
        p->setRange(0, 3);
        p->setDisplayRange(0, 3);
        p->setAnimates(true);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamClockHoursMode);
        p->setLabels("Hours Mode", "Hours Mode", "Hours Mode");
        p->setHint("Hour wrapping and formatting convention");
        p->appendOption("24-Hour (00-23)");
        p->appendOption("12-Hour (01-12)");
        p->appendOption("Stopwatch (00-99)");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamLeadingZeros);
        p->setLabels("Leading Zeros", "Leading Zeros", "Leading Zeros");
        p->setHint("Illuminate leading zero on the leftmost visible unit (subsequent units always remain zero-padded)");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamClockColonMode);
        p->setLabels("Colon Mode", "Colon Mode", "Colon Mode");
        p->setHint("Illumination behavior of the NE-2 colon separator bulbs");
        p->appendOption("Steady On");
        p->appendOption("Blink 1 Hz");
        p->appendOption("Pulse 1 Hz");
        p->appendOption("Off");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }

    describeSharedTailGroups(desc, page, context, true);
}

void describeDateInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    OFX::PageParamDescriptor* page = describeClipsAndPage(desc, context);

    // 1. Date Group
    OFX::GroupParamDescriptor* grpDate = desc.defineGroupParam(kParamGroupDateValue);
    grpDate->setLabels("Date", "Date", "Date");
    grpDate->setOpen(true);

    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamDateYear);
        p->setLabels("Year", "Year", "Year");
        p->setHint("Gregorian year (keyframe directly for smooth leap-year accurate calendar rollover)");
        p->setDefault(1969.0);
        p->setRange(0.0, 9999.0);
        p->setDisplayRange(1900.0, 2100.0);
        p->setIncrement(1.0);
        p->setAnimates(true);
        p->setParent(*grpDate);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamDateMonth);
        p->setLabels("Month", "Month", "Month");
        p->setHint("Gregorian month (1-12; rolls across December <-> January automatically)");
        p->setDefault(7.0);
        p->setRange(-10000.0, 10000.0);
        p->setDisplayRange(1.0, 12.0);
        p->setIncrement(1.0);
        p->setAnimates(true);
        p->setParent(*grpDate);
        page->addChild(*p);
    }
    {
        OFX::DoubleParamDescriptor* p = desc.defineDoubleParam(kParamDateDay);
        p->setLabels("Day", "Day", "Day");
        p->setHint("Day of month (1-31; accounts for 28/29/30/31-day months and century leap-year rules)");
        p->setDefault(20.0);
        p->setRange(-100000.0, 100000.0);
        p->setDisplayRange(1.0, 31.0);
        p->setIncrement(1.0);
        p->setAnimates(true);
        p->setParent(*grpDate);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamStepKeyframes);
        p->setLabels("Step at Keyframes", "Step at Keyframes", "Step at Keyframes");
        p->setHint("Hold each keyframed date steady until the next keyframe instead of counting through intervening calendar days");
        p->setDefault(false);
        p->setAnimates(false);
        p->setParent(*grpDate);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamDisplayPower);
        p->setLabels("Display Power", "Display Power", "Display Power");
        p->setHint("Turn all tube and separator filaments on or off (keyframeable with smooth cross-fade)");
        p->setDefault(true);
        p->setAnimates(true);
        p->setParent(*grpDate);
        page->addChild(*p);
    }

    // 2. Display Format Group
    OFX::GroupParamDescriptor* grpFmt = desc.defineGroupParam(kParamGroupDateFormat);
    grpFmt->setLabels("Display Format", "Display Format", "Display Format");
    grpFmt->setOpen(true);

    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamDateShowYear);
        p->setLabels("Show Year", "Show Year", "Show Year");
        p->setHint("Include year tubes in the display");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamDateShowMonth);
        p->setLabels("Show Month", "Show Month", "Show Month");
        p->setHint("Include month tubes in the display");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamDateShowDay);
        p->setLabels("Show Day", "Show Day", "Show Day");
        p->setHint("Include day tubes in the display");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamDateOrder);
        p->setLabels("Date Order", "Date Order", "Date Order");
        p->setHint("Display order of year, month, and day units");
        p->appendOption("Y-M-D");
        p->appendOption("M-D-Y");
        p->appendOption("D-M-Y");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamDateYearFormat);
        p->setLabels("Year Format", "Year Format", "Year Format");
        p->setHint("Display 4-digit full year (YYYY) or 2-digit short year (YY)");
        p->appendOption("4-Digit (YYYY)");
        p->appendOption("2-Digit (YY)");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::ChoiceParamDescriptor* p = desc.defineChoiceParam(kParamDateSeparator);
        p->setLabels("Separator Style", "Separator Style", "Separator Style");
        p->setHint("Separator placed between visible date units");
        p->appendOption("Decimal Dot (.)");
        p->appendOption("Colon (:)");
        p->appendOption("Space");
        p->setDefault(0);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }
    {
        OFX::BooleanParamDescriptor* p = desc.defineBooleanParam(kParamLeadingZeros);
        p->setLabels("Leading Zeros", "Leading Zeros", "Leading Zeros");
        p->setHint("Illuminate leading zeros on single-digit months, days, and short years");
        p->setDefault(true);
        p->setAnimates(false);
        p->setParent(*grpFmt);
        page->addChild(*p);
    }

    describeSharedTailGroups(desc, page, context, true);
}

} // namespace

// ============================================================================
// Factory Definitions (6 distinct CRTP subclasses for 6 OFX entry points)
// ============================================================================

NixieTubeGeneratorFactory::NixieTubeGeneratorFactory()
    : OFX::PluginFactoryHelper<NixieTubeGeneratorFactory>(kTubeGeneratorId, kPluginVersionMajor, kPluginVersionMinor) {}

void NixieTubeGeneratorFactory::describe(OFX::ImageEffectDescriptor& desc) {
    describeEffectMeta(desc, kTubePluginName, kTubePluginDescription, OFX::eContextGenerator);
}

void NixieTubeGeneratorFactory::describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    describeTubeInContext(desc, context);
}

OFX::ImageEffect* NixieTubeGeneratorFactory::createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) {
    return new NixieTubePlugin(handle);
}

NixieTubeFilterFactory::NixieTubeFilterFactory()
    : OFX::PluginFactoryHelper<NixieTubeFilterFactory>(kTubeFilterId, kPluginVersionMajor, kPluginVersionMinor) {}

void NixieTubeFilterFactory::describe(OFX::ImageEffectDescriptor& desc) {
    describeEffectMeta(desc, kTubePluginName, kTubePluginDescription, OFX::eContextFilter);
}

void NixieTubeFilterFactory::describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    describeTubeInContext(desc, context);
}

OFX::ImageEffect* NixieTubeFilterFactory::createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) {
    return new NixieTubePlugin(handle);
}

NixieClockGeneratorFactory::NixieClockGeneratorFactory()
    : OFX::PluginFactoryHelper<NixieClockGeneratorFactory>(kClockGeneratorId, kPluginVersionMajor, kPluginVersionMinor) {}

void NixieClockGeneratorFactory::describe(OFX::ImageEffectDescriptor& desc) {
    describeEffectMeta(desc, kClockPluginName, kClockPluginDescription, OFX::eContextGenerator);
}

void NixieClockGeneratorFactory::describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    describeClockInContext(desc, context);
}

OFX::ImageEffect* NixieClockGeneratorFactory::createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) {
    return new NixieClockPlugin(handle);
}

NixieClockFilterFactory::NixieClockFilterFactory()
    : OFX::PluginFactoryHelper<NixieClockFilterFactory>(kClockFilterId, kPluginVersionMajor, kPluginVersionMinor) {}

void NixieClockFilterFactory::describe(OFX::ImageEffectDescriptor& desc) {
    describeEffectMeta(desc, kClockPluginName, kClockPluginDescription, OFX::eContextFilter);
}

void NixieClockFilterFactory::describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    describeClockInContext(desc, context);
}

OFX::ImageEffect* NixieClockFilterFactory::createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) {
    return new NixieClockPlugin(handle);
}

NixieDateGeneratorFactory::NixieDateGeneratorFactory()
    : OFX::PluginFactoryHelper<NixieDateGeneratorFactory>(kDateGeneratorId, kPluginVersionMajor, kPluginVersionMinor) {}

void NixieDateGeneratorFactory::describe(OFX::ImageEffectDescriptor& desc) {
    describeEffectMeta(desc, kDatePluginName, kDatePluginDescription, OFX::eContextGenerator);
}

void NixieDateGeneratorFactory::describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    describeDateInContext(desc, context);
}

OFX::ImageEffect* NixieDateGeneratorFactory::createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) {
    return new NixieDatePlugin(handle);
}

NixieDateFilterFactory::NixieDateFilterFactory()
    : OFX::PluginFactoryHelper<NixieDateFilterFactory>(kDateFilterId, kPluginVersionMajor, kPluginVersionMinor) {}

void NixieDateFilterFactory::describe(OFX::ImageEffectDescriptor& desc) {
    describeEffectMeta(desc, kDatePluginName, kDatePluginDescription, OFX::eContextFilter);
}

void NixieDateFilterFactory::describeInContext(OFX::ImageEffectDescriptor& desc, OFX::ContextEnum context) {
    describeDateInContext(desc, context);
}

OFX::ImageEffect* NixieDateFilterFactory::createInstance(OfxImageEffectHandle handle, OFX::ContextEnum) {
    return new NixieDatePlugin(handle);
}

} // namespace nixie

namespace OFX {
namespace Plugin {
void getPluginIDs(PluginFactoryArray& ids) {
    static nixie::NixieTubeGeneratorFactory  tubeGeneratorFactory;
    static nixie::NixieTubeFilterFactory     tubeFilterFactory;
    static nixie::NixieClockGeneratorFactory clockGeneratorFactory;
    static nixie::NixieClockFilterFactory    clockFilterFactory;
    static nixie::NixieDateGeneratorFactory  dateGeneratorFactory;
    static nixie::NixieDateFilterFactory     dateFilterFactory;

    ids.push_back(&tubeGeneratorFactory);
    ids.push_back(&tubeFilterFactory);
    ids.push_back(&clockGeneratorFactory);
    ids.push_back(&clockFilterFactory);
    ids.push_back(&dateGeneratorFactory);
    ids.push_back(&dateFilterFactory);
}
} // namespace Plugin
} // namespace OFX
