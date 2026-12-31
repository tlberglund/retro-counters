#pragma once

#include "ColorTransform.h"
#include "LabelRasterizer.h"
#include "Layout.h"

#include <memory>
#include <string>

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
    float edgeWear       = 0.35f; // Bare-metal wear along convex chamfer ridges (0..1)
    float glassGlare     = 0.12f; // Subtle recessed window glass reflection (0..1, 0 = off)

    float cavityOpacity  = 1.0f;
    float innerShadow    = 0.65f;
    float outerShadow    = 0.75f;

    // Independent 4-way bezel flanges (corner screws stay locked to outer corners)
    float padTop         = 0.070f;
    float padBottom      = 0.070f;
    float padLeft        = 0.082f;
    float padRight       = 0.082f;
    float bevelWidth     = 0.012f;
    float screwSize      = 0.040f;
    float screwOffset    = 0.040f; // Inset distance from each outer bezel corner (in bezel scale units)
    float pointerSize    = 0.024f;

    // 2.5D shaded Frame Label (engraved, paint-filled, embossed, or thick enamel)
    std::string labelText;
    int labelFontPreset             = 0; // Index into curated presets (13 = custom font name)
    std::string labelCustomFont;
    float labelSize                 = 0.042f;
    float labelTracking             = 1.08f;
    LabelAnchor labelAnchor         = LabelAnchor::TopFlange;
    float labelOffsetX              = 0.0f;
    float labelOffsetY              = 0.0f;
    LabelAppearance labelAppearance = LabelAppearance::EngravedStamped;
    float labelDepth                = 0.85f;
    float labelColorR               = 0.90f;
    float labelColorG               = 0.87f;
    float labelColorB               = 0.78f;
};

struct MetalFrameGeometry {
    bool valid          = false;
    // Window cutout center & dimensions (OpenFX bottom-up pixels)
    float cx            = 0.0f;
    float cy            = 0.0f;
    float winW          = 0.0f;
    float winH          = 0.0f;
    float winR          = 0.0f;
    // Outer bezel center & dimensions (shifts asymmetrically with independent 4-way flanges)
    float outerCx       = 0.0f;
    float outerCy       = 0.0f;
    float outerW        = 0.0f;
    float outerH        = 0.0f;
    float outerR        = 0.0f;
    float padTopPx      = 0.0f;
    float padBottomPx   = 0.0f;
    float padLeftPx     = 0.0f;
    float padRightPx    = 0.0f;
    float scaleRef      = 0.0f;
    float bevelPx       = 0.0f;
    float screwDiamPx   = 0.0f;
    float pointerSizePx = 0.0f;
    // Corner-locked screw centers (0=TL, 1=TR, 2=BL, 3=BR)
    float screwX[4]     = {0.0f, 0.0f, 0.0f, 0.0f};
    float screwY[4]     = {0.0f, 0.0f, 0.0f, 0.0f};
    // Bounding box half-extents around (outerCx, outerCy)
    float boundHalfW    = 0.0f;
    float boundHalfH    = 0.0f;
    // Frame label placement & cached raster (RG32F: coverage + beveled height)
    float labelCx       = 0.0f;
    float labelCy       = 0.0f;
    float labelSizePx   = 0.0f;
    float labelOriginX  = 0.0f;
    float labelOriginY  = 0.0f;
    std::shared_ptr<const LabelRaster> labelRaster;
};

struct MetalFrameSample {
    float winMask           = 0.0f;
    float innerShadowFactor = 1.0f;
    float cavityAlpha       = 0.0f;
    Float3 glassGlareRgb    = {0.0f, 0.0f, 0.0f};
    float glassGlareAlpha   = 0.0f;
    Float3 pointerRgb       = {0.0f, 0.0f, 0.0f};
    float pointerAlpha      = 0.0f;
    Float3 bezelRgb         = {0.0f, 0.0f, 0.0f};
    float bezelAlpha        = 0.0f;
    float dropShadowAlpha   = 0.0f;
};

// Computes auto-fitting 2.5D cast-metal bezel geometry (and cached CoreText label raster if non-empty).
MetalFrameGeometry computeMetalFrameGeometry(const DisplayLayout& layout,
                                             const MetalFrameParams& params);

// Evaluates only the anti-aliased window mask at pixel center (pxCenter, pyCenter).
float evaluateMetalFrameWindowMask(const MetalFrameGeometry& geom,
                                   float pxCenter,
                                   float pyCenter);

// Evaluates all 2.5D PBR cast-metal frame layers at pixel center (pxCenter, pyCenter) in OpenFX bottom-up pixel coords.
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
