#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

namespace nixie {

static constexpr int kNumAssetLayers = 11; // 0 = base_off, 1..10 = delta_0..delta_9
static constexpr int kNumSepLayers   = 4;  // 0 = colon_off, 1 = colon_delta, 2 = decimal_off, 3 = decimal_delta

inline float halfToFloat(uint16_t h) {
#if defined(__aarch64__) && defined(__clang__)
    __fp16 fp;
    std::memcpy(&fp, &h, sizeof(uint16_t));
    return static_cast<float>(fp);
#else
    uint32_t sign = (static_cast<uint32_t>(h) & 0x8000u) << 16;
    uint32_t exp = (h >> 10) & 0x1Fu;
    uint32_t mant = h & 0x03FFu;
    uint32_t f;
    if (exp == 0) {
        if (mant == 0) {
            f = sign;
        } else {
            exp = 1;
            while ((mant & 0x0400u) == 0) {
                mant <<= 1;
                --exp;
            }
            mant &= 0x03FFu;
            f = sign | ((exp + 112) << 23) | (mant << 13);
        }
    } else if (exp == 31) {
        f = sign | 0x7F800000u | (mant << 13);
    } else {
        f = sign | ((exp + 112) << 23) | (mant << 13);
    }
    float out;
    std::memcpy(&out, &f, sizeof(float));
    return out;
#endif
}

inline uint16_t floatToHalf(float v) {
#if defined(__aarch64__) && defined(__clang__)
    __fp16 fp = static_cast<__fp16>(v);
    uint16_t h;
    std::memcpy(&h, &fp, sizeof(uint16_t));
    return h;
#else
    uint32_t f;
    std::memcpy(&f, &v, sizeof(float));
    uint32_t sign = (f >> 16) & 0x8000u;
    int32_t exp = static_cast<int32_t>((f >> 23) & 0xFFu) - 127 + 15;
    uint32_t mant = f & 0x007FFFFFu;
    if (exp <= 0) {
        if (exp < -10) return static_cast<uint16_t>(sign);
        mant = (mant | 0x00800000u) >> (1 - exp);
        return static_cast<uint16_t>(sign | ((mant + 0x00001000u) >> 13));
    }
    if (exp >= 31) {
        return static_cast<uint16_t>(sign | 0x7C00u);
    }
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exp) << 10) | ((mant + 0x00001000u) >> 13));
#endif
}

struct TubeAssetSet {
    int width = 0;
    int height = 0;
    int sepWidth = 0;
    int sepHeight = 0;
    bool hasSeparators = false;
    std::string sourceDir;
    std::string cacheKey;
    // 11 layers of interleaved RGBA16F (width * height * 4 uint16_t), top-down EXR scanline order.
    // Layer 0 = base_off, Layer 1..10 = delta_0..delta_9.
    std::array<std::vector<uint16_t>, kNumAssetLayers> layersHalf;
    // 4 separator layers of interleaved RGBA16F (sepWidth * sepHeight * 4 uint16_t), top-down EXR order.
    // Layer 0 = colon_off, 1 = colon_delta, 2 = decimal_off, 3 = decimal_delta.
    std::array<std::vector<uint16_t>, kNumSepLayers> sepLayersHalf;

    bool valid() const {
        if (width <= 0 || height <= 0) return false;
        const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
        for (const auto& layer : layersHalf) {
            if (layer.size() != expected) return false;
        }
        if (hasSeparators) {
            if (sepWidth <= 0 || sepHeight <= 0) return false;
            const size_t sepExpected = static_cast<size_t>(sepWidth) * static_cast<size_t>(sepHeight) * 4;
            for (const auto& layer : sepLayersHalf) {
                if (layer.size() != sepExpected) return false;
            }
        }
        return true;
    }
};

// Resolves the bundled assets directory relative to the loaded binary via dladdr():
// <bundle>/Contents/MacOS/NixieTube.ofx -> <bundle>/Contents/Resources/assets
std::string resolveBundledAssetsDir();

// Loads all 11 EXR files from `dir` directly (without cache), optionally auto-cropping
// transparent margins when any side exceeds 16 pixels of alpha <= 1e-4.
// Returns nullptr and populates `errorOut` on failure.
std::shared_ptr<TubeAssetSet> loadAssetSetFromDir(const std::string& dir,
                                                  std::string* errorOut = nullptr,
                                                  bool autoCrop = true);

// Thread-safe shared cache of loaded asset sets.
class AssetCache {
public:
    static AssetCache& instance();

    // Loads assets from `customDir` if non-empty and valid; otherwise falls back to
    // `bundledDir` (or resolveBundledAssetsDir() if `bundledDir` is empty).
    // Sets `*usedFallbackOut` to true when `customDir` was non-empty but failed and fallback was used.
    std::shared_ptr<const TubeAssetSet> getOrLoad(const std::string& customDir,
                                                  const std::string& bundledDir = "",
                                                  bool* usedFallbackOut = nullptr,
                                                  std::string* errorOut = nullptr);

    void clear();
    size_t cachedCount() const;

private:
    AssetCache() = default;
    std::shared_ptr<const TubeAssetSet> getOrLoadSingle(const std::string& dir, std::string* errorOut);
};

} // namespace nixie
