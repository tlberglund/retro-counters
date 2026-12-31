#pragma once

#include "ColorTransform.h"
#include "Layout.h"

namespace nixie {

struct MetalFrameParams {
    bool enabled         = false; // Default false in low-level RenderParams (tests stay backward-compatible); OFX plugin defaults true
    float windowHeight   = 1.0f;  // 0.2..3.0 (1.0 cleanly frames full Nixie tube height)
    float windowWidthPad = 0.0f;  // -0.5..1.0 (horizontal breathing room trim in tube-height units)
    float windowYOffset  = 0.0f;  // -1.0..1.0 (vertical frame offset in tube-height units; + moves up, - moves down)
    float frameScale     = 1.0f;  // 0.15..3.0 master bezel thickness scale
    float cornerRadius   = 0.10f; // 0.0..0.5 die-cast corner rounding
    bool showScrews      = true;
    bool showPointers    = false; // Off by default for Nixie tubes (no mechanical drum row), toggleable to match rotary counters

    float metalColorR    = 0.38f;
    float metalColorG    = 0.395f;
    float metalColorB    = 0.405f;
    float bezelOpacity   = 1.0f;
    float crinkleAmount  = 0.25f;
    float bevelHighlight = 0.72f;
    float bevelShadow    = 0.75f;

    float cavityOpacity  = 1.0f;
    float innerShadow    = 0.65f;
    float outerShadow    = 0.75f;

    float padX           = 0.082f;
    float padY           = 0.070f;
    float bevelWidth     = 0.012f;
    float screwSize      = 0.040f;
    float pointerSize    = 0.024f;
};

struct MetalFrameGeometry {
    bool valid          = false;
    float cx            = 0.0f;
    float cy            = 0.0f;
    float winW          = 0.0f;
    float winH          = 0.0f;
    float winR          = 0.0f;
    float outerW        = 0.0f;
    float outerH        = 0.0f;
    float outerR        = 0.0f;
    float padXPx        = 0.0f;
    float padYPx        = 0.0f;
    float scaleRef      = 0.0f;
    float bevelPx       = 0.0f;
    float screwDiamPx   = 0.0f;
    float pointerSizePx = 0.0f;
    float boundHalfW    = 0.0f;
    float boundHalfH    = 0.0f;
};

struct MetalFrameSample {
    float winMask           = 0.0f;
    float innerShadowFactor = 1.0f;
    float cavityAlpha       = 0.0f;
    Float3 pointerRgb       = {0.0f, 0.0f, 0.0f};
    float pointerAlpha      = 0.0f;
    Float3 bezelRgb         = {0.0f, 0.0f, 0.0f};
    float bezelAlpha        = 0.0f;
    float dropShadowAlpha   = 0.0f;
};

// Computes auto-fitting cast-metal bezel geometry around the active DisplayLayout slots.
MetalFrameGeometry computeMetalFrameGeometry(const DisplayLayout& layout,
                                             const MetalFrameParams& params);

// Evaluates only the anti-aliased window mask at pixel center (pxCenter, pyCenter).
float evaluateMetalFrameWindowMask(const MetalFrameGeometry& geom,
                                   float pxCenter,
                                   float pyCenter);

// Evaluates all cast-metal frame layers at pixel center (pxCenter, pyCenter) in OpenFX bottom-up pixel coords.
MetalFrameSample evaluateMetalFramePixel(const MetalFrameGeometry& geom,
                                         const MetalFrameParams& params,
                                         float pxCenter,
                                         float pyCenter);

// Composites linear tube + glow + procedural metal frame layers into target OutputColorSpace (with optional bg Over).
Float4 compositeMetalFramePixel(Float4 tubeLinearRec709,
                                Float3 glowLinearRec709,
                                Float4 bgEncoded,
                                bool compositeOverBg,
                                OutputColorSpace cs,
                                const MetalFrameSample& frameSample);

} // namespace nixie
