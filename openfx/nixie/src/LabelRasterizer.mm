#import <CoreGraphics/CoreGraphics.h>
#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

#include "LabelRasterizer.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <list>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace nixie {

namespace {

struct FontPresetInfo {
    const char* displayName;
    const char* psName;
};

constexpr FontPresetInfo kFontPresets[kNumLabelFontPresets] = {
    {"DIN Alternate Bold",      "DINAlternate-Bold"},
    {"DIN Condensed Bold",      "DINCondensed-Bold"},
    {"Futura Bold",             "Futura-Bold"},
    {"Futura Medium",           "Futura-Medium"},
    {"Helvetica Neue Bold",     "HelveticaNeue-Bold"},
    {"Helvetica Neue Medium",   "HelveticaNeue-Medium"},
    {"Avenir Next Bold",        "AvenirNext-Bold"},
    {"Gill Sans SemiBold",      "GillSans-SemiBold"},
    {"Copperplate Bold",        "Copperplate-Bold"},
    {"Optima Bold",             "Optima-Bold"},
    {"Menlo Bold",              "Menlo-Bold"},
    {"Courier New Bold",        "CourierNewPS-BoldMT"},
    {"American Typewriter Bold","AmericanTypewriter-Bold"},
    {"Custom Font Name",        "DINAlternate-Bold"},
};

bool isWhitespaceOnly(const std::string& s) {
    for (unsigned char c : s) {
        if (c > 32) return false;
    }
    return true;
}

std::string trimCopy(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && static_cast<unsigned char>(s[a]) <= 32) ++a;
    size_t b = s.size();
    while (b > a && static_cast<unsigned char>(s[b - 1]) <= 32) --b;
    return s.substr(a, b - a);
}

CTFontRef createResolvedCTFont(const std::string& fontName, float sizePx) {
    const CGFloat sz = static_cast<CGFloat>(std::max(4.0f, std::min(1200.0f, sizePx)));
    const std::string trimmed = trimCopy(fontName);
    if (!trimmed.empty()) {
        NSString* nsName = [NSString stringWithUTF8String:trimmed.c_str()];
        if (nsName) {
            // 1. Try direct PostScript / display / family match via CTFontDescriptor
            NSDictionary* attrs = @{ (NSString*)kCTFontDisplayNameAttribute : nsName };
            CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes((__bridge CFDictionaryRef)attrs);
            if (desc) {
                CTFontDescriptorRef matched = CTFontDescriptorCreateMatchingFontDescriptor(desc, nullptr);
                CFRelease(desc);
                if (matched) {
                    CTFontRef font = CTFontCreateWithFontDescriptor(matched, sz, nullptr);
                    CFRelease(matched);
                    if (font) return font;
                }
            }
            // 2. Fallback to CTFontCreateWithName (handles PostScript names and family names)
            CTFontRef font = CTFontCreateWithName((__bridge CFStringRef)nsName, sz, nullptr);
            if (font) return font;
        }
    }
    return CTFontCreateWithName(CFSTR("DINAlternate-Bold"), sz, nullptr);
}

void separableGaussianBlur(const std::vector<float>& src,
                           std::vector<float>& dst,
                           int w,
                           int h,
                           float sigma) {
    dst.resize(src.size(), 0.0f);
    if (w <= 0 || h <= 0) return;
    if (sigma <= 0.15f) {
        dst = src;
        return;
    }

    const int radius = std::max(1, std::min(32, static_cast<int>(std::ceil(sigma * 3.0f))));
    std::vector<float> kernel(static_cast<size_t>(radius + 1), 0.0f);
    const float inv2s2 = 1.0f / (2.0f * sigma * sigma);
    float sum = 1.0f;
    kernel[0] = 1.0f;
    for (int i = 1; i <= radius; ++i) {
        const float v = std::exp(-static_cast<float>(i * i) * inv2s2);
        kernel[static_cast<size_t>(i)] = v;
        sum += 2.0f * v;
    }
    const float invSum = 1.0f / sum;
    for (float& k : kernel) k *= invSum;

    std::vector<float> tmp(src.size(), 0.0f);

    // Horizontal pass
    for (int y = 0; y < h; ++y) {
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; ++x) {
            float acc = kernel[0] * src[row + static_cast<size_t>(x)];
            for (int k = 1; k <= radius; ++k) {
                const float wk = kernel[static_cast<size_t>(k)];
                const float l = (x - k >= 0) ? src[row + static_cast<size_t>(x - k)] : 0.0f;
                const float r = (x + k < w)  ? src[row + static_cast<size_t>(x + k)] : 0.0f;
                acc += wk * (l + r);
            }
            tmp[row + static_cast<size_t>(x)] = acc;
        }
    }

    // Vertical pass
    for (int y = 0; y < h; ++y) {
        const size_t row = static_cast<size_t>(y) * static_cast<size_t>(w);
        for (int x = 0; x < w; ++x) {
            float acc = kernel[0] * tmp[row + static_cast<size_t>(x)];
            for (int k = 1; k <= radius; ++k) {
                const float wk = kernel[static_cast<size_t>(k)];
                const float d = (y - k >= 0) ? tmp[static_cast<size_t>(y - k) * static_cast<size_t>(w) + static_cast<size_t>(x)] : 0.0f;
                const float u = (y + k < h)  ? tmp[static_cast<size_t>(y + k) * static_cast<size_t>(w) + static_cast<size_t>(x)] : 0.0f;
                acc += wk * (d + u);
            }
            dst[row + static_cast<size_t>(x)] = std::max(0.0f, std::min(1.0f, acc));
        }
    }
}

struct CacheEntry {
    std::string key;
    std::shared_ptr<const LabelRaster> raster;
};

constexpr size_t kMaxLabelCacheEntries = 32;

std::mutex& labelCacheMutex() {
    static std::mutex m;
    return m;
}

std::list<CacheEntry>& labelCacheLru() {
    static std::list<CacheEntry> l;
    return l;
}

std::unordered_map<std::string, std::list<CacheEntry>::iterator>& labelCacheMap() {
    static std::unordered_map<std::string, std::list<CacheEntry>::iterator> m;
    return m;
}

std::atomic<uint64_t> gNextLabelCacheId{1};

} // namespace

const char* labelFontPresetDisplayName(int presetIndex) {
    const int idx = std::max(0, std::min(kNumLabelFontPresets - 1, presetIndex));
    return kFontPresets[idx].displayName;
}

const char* labelFontPresetPostScriptName(int presetIndex) {
    const int idx = std::max(0, std::min(kNumLabelFontPresets - 1, presetIndex));
    return kFontPresets[idx].psName;
}

std::shared_ptr<const LabelRaster> rasterizeFrameLabel(const std::string& text,
                                                       int fontPreset,
                                                       const std::string& customFontName,
                                                       float fontSizePx,
                                                       float tracking,
                                                       LabelAppearance appearance,
                                                       float scaleRefPx) {
    if (text.empty() || isWhitespaceOnly(text)) {
        return nullptr;
    }

    const float clampedSize = std::max(4.0f, std::min(1200.0f, fontSizePx));
    const float clampedTrack = std::max(0.5f, std::min(3.0f, tracking));

    // Match Fusion's appearance-tuned bevel blur radii (resolution-scaled from 4K baseline)
    float baseBlurPx = 1.85f;
    if (appearance == LabelAppearance::EmbossedRaised) {
        baseBlurPx = 2.20f;
    } else if (appearance == LabelAppearance::PaintedThickEnamel) {
        baseBlurPx = 1.05f;
    }
    const float resScale = std::max(0.30f, scaleRefPx / 2160.0f);
    const float blurSigma = std::max(0.45f, std::min(10.0f, baseBlurPx * resScale));

    std::string resolvedFont;
    if (fontPreset == kLabelFontPresetCustom && !isWhitespaceOnly(customFontName)) {
        resolvedFont = trimCopy(customFontName);
    } else {
        resolvedFont = labelFontPresetPostScriptName(fontPreset);
    }

    // Quantize floats to avoid unnecessary cache churn while remaining sub-pixel accurate
    const int qSize  = static_cast<int>(std::lround(clampedSize * 4.0f));
    const int qTrack = static_cast<int>(std::lround(clampedTrack * 100.0f));
    const int qBlur  = static_cast<int>(std::lround(blurSigma * 20.0f));

    std::ostringstream keyStream;
    keyStream << text << '\x1f' << resolvedFont << '\x1f'
              << qSize << '\x1f' << qTrack << '\x1f' << qBlur;
    const std::string cacheKey = keyStream.str();

    {
        std::lock_guard<std::mutex> lock(labelCacheMutex());
        auto& cmap = labelCacheMap();
        auto it = cmap.find(cacheKey);
        if (it != cmap.end()) {
            // Move to front (MRU)
            auto& lru = labelCacheLru();
            lru.splice(lru.begin(), lru, it->second);
            return it->second->raster;
        }
    }

    // Rasterize via macOS CoreText + CoreGraphics outside the cache lock
    std::shared_ptr<LabelRaster> raster;
    @autoreleasepool {
        NSString* nsText = [NSString stringWithUTF8String:text.c_str()];
        if (!nsText || nsText.length == 0) {
            return nullptr;
        }

        CTFontRef font = createResolvedCTFont(resolvedFont, clampedSize);
        if (!font) {
            return nullptr;
        }

        // Convert Fusion-like tracking multiplier (1.0 = default, 1.08 = slightly open) to CoreText kern
        const CGFloat kernPx = static_cast<CGFloat>((clampedTrack - 1.0f) * clampedSize * 0.55f);

        CGColorSpaceRef graySpace = CGColorSpaceCreateDeviceGray();
        const CGFloat whiteComps[2] = {1.0, 1.0};
        CGColorRef whiteColor = CGColorCreate(graySpace, whiteComps);

        NSDictionary* attrs = @{
            (NSString*)kCTFontAttributeName            : (__bridge id)font,
            (NSString*)kCTForegroundColorAttributeName : (__bridge id)whiteColor,
            (NSString*)kCTKernAttributeName            : @(kernPx),
        };
        NSAttributedString* attrStr = [[NSAttributedString alloc] initWithString:nsText attributes:attrs];
        CTLineRef line = CTLineCreateWithAttributedString((__bridge CFAttributedStringRef)attrStr);

        CGFloat ascent = 0.0, descent = 0.0, leading = 0.0;
        const double typoW = CTLineGetTypographicBounds(line, &ascent, &descent, &leading);

        // Measure optical glyph bounds using a tiny scratch context
        uint8_t scratchPx = 0;
        CGContextRef scratchCtx = CGBitmapContextCreate(&scratchPx, 1, 1, 8, 1, graySpace, kCGImageAlphaNone);
        CGRect imgBounds = CGRectZero;
        if (scratchCtx) {
            CGContextSetTextMatrix(scratchCtx, CGAffineTransformIdentity);
            imgBounds = CTLineGetImageBounds(line, scratchCtx);
            CGContextRelease(scratchCtx);
        }

        const double minX = std::min(0.0, static_cast<double>(CGRectGetMinX(imgBounds)));
        const double maxX = std::max(typoW, static_cast<double>(CGRectGetMaxX(imgBounds)));
        const double minY = std::min(-static_cast<double>(descent), static_cast<double>(CGRectGetMinY(imgBounds)));
        const double maxY = std::max(static_cast<double>(ascent), static_cast<double>(CGRectGetMaxY(imgBounds)));

        const int pad = std::max(8, static_cast<int>(std::ceil(blurSigma * 3.5f)) + 4);
        const int bmpW = std::max(1, std::min(4096, static_cast<int>(std::ceil(maxX - minX)) + 2 * pad));
        const int bmpH = std::max(1, std::min(4096, static_cast<int>(std::ceil(maxY - minY)) + 2 * pad));

        std::vector<uint8_t> grayBuf(static_cast<size_t>(bmpW) * static_cast<size_t>(bmpH), 0);
        CGContextRef ctx = CGBitmapContextCreate(
            grayBuf.data(),
            static_cast<size_t>(bmpW),
            static_cast<size_t>(bmpH),
            8,
            static_cast<size_t>(bmpW),
            graySpace,
            kCGImageAlphaNone);

        if (ctx) {
            CGContextSetAllowsAntialiasing(ctx, true);
            CGContextSetShouldAntialias(ctx, true);
            CGContextSetAllowsFontSmoothing(ctx, false);
            CGContextSetShouldSmoothFonts(ctx, false);
            CGContextSetTextMatrix(ctx, CGAffineTransformIdentity);
            CGContextSetTextPosition(ctx,
                                     static_cast<CGFloat>(pad - minX),
                                     static_cast<CGFloat>(pad - minY));
            CTLineDraw(line, ctx);
            CGContextRelease(ctx);

            // Convert top-down CG buffer to bottom-up OpenFX coverage float array and measure exact ink bbox
            std::vector<float> cov(static_cast<size_t>(bmpW) * static_cast<size_t>(bmpH), 0.0f);
            int inkMinX = bmpW, inkMaxX = -1;
            int inkMinY = bmpH, inkMaxY = -1;
            constexpr float inv255 = 1.0f / 255.0f;

            for (int y = 0; y < bmpH; ++y) {
                const int cgRow = bmpH - 1 - y; // Flip to OpenFX bottom-up
                const size_t srcOff = static_cast<size_t>(cgRow) * static_cast<size_t>(bmpW);
                const size_t dstOff = static_cast<size_t>(y) * static_cast<size_t>(bmpW);
                for (int x = 0; x < bmpW; ++x) {
                    const uint8_t v = grayBuf[srcOff + static_cast<size_t>(x)];
                    if (v > 0) {
                        cov[dstOff + static_cast<size_t>(x)] = static_cast<float>(v) * inv255;
                        if (v >= 8) {
                            if (x < inkMinX) inkMinX = x;
                            if (x > inkMaxX) inkMaxX = x;
                            if (y < inkMinY) inkMinY = y;
                            if (y > inkMaxY) inkMaxY = y;
                        }
                    }
                }
            }

            if (inkMaxX >= inkMinX && inkMaxY >= inkMinY) {
                std::vector<float> bevel;
                separableGaussianBlur(cov, bevel, bmpW, bmpH, blurSigma);

                raster = std::make_shared<LabelRaster>();
                raster->width = bmpW;
                raster->height = bmpH;
                raster->centerX = 0.5f * static_cast<float>(inkMinX + inkMaxX + 1);
                raster->centerY = 0.5f * static_cast<float>(inkMinY + inkMaxY + 1);
                raster->cacheId = gNextLabelCacheId.fetch_add(1, std::memory_order_relaxed);
                raster->rgData.resize(static_cast<size_t>(bmpW) * static_cast<size_t>(bmpH) * 2);
                for (size_t i = 0; i < cov.size(); ++i) {
                    raster->rgData[i * 2 + 0] = cov[i];
                    raster->rgData[i * 2 + 1] = bevel[i];
                }
            }
        }

        CFRelease(line);
        [attrStr release];
        CGColorRelease(whiteColor);
        CGColorSpaceRelease(graySpace);
        CFRelease(font);
    }

    if (!raster || !raster->valid()) {
        return nullptr;
    }

    {
        std::lock_guard<std::mutex> lock(labelCacheMutex());
        auto& cmap = labelCacheMap();
        auto& lru = labelCacheLru();
        auto existing = cmap.find(cacheKey);
        if (existing != cmap.end()) {
            lru.splice(lru.begin(), lru, existing->second);
            return existing->second->raster;
        }
        lru.push_front(CacheEntry{cacheKey, raster});
        cmap[cacheKey] = lru.begin();
        while (lru.size() > kMaxLabelCacheEntries) {
            cmap.erase(lru.back().key);
            lru.pop_back();
        }
    }

    return raster;
}

} // namespace nixie
