#include "AssetLoader.h"

#include <zlib.h>
#define TINYEXR_USE_MINIZ 0
#define TINYEXR_IMPLEMENTATION
#include "tinyexr.h"

#include <algorithm>
#include <cmath>
#include <dlfcn.h>
#include <filesystem>
#include <mutex>
#include <unordered_map>

namespace nixie {

namespace {

constexpr std::array<const char*, kNumAssetLayers> kLayerFileNames = {
    "base_off.exr",
    "delta_0.exr",
    "delta_1.exr",
    "delta_2.exr",
    "delta_3.exr",
    "delta_4.exr",
    "delta_5.exr",
    "delta_6.exr",
    "delta_7.exr",
    "delta_8.exr",
    "delta_9.exr",
};

constexpr std::array<const char*, kNumSepLayers> kSepFileNames = {
    "colon_off.exr",
    "colon_delta.exr",
    "decimal_off.exr",
    "decimal_delta.exr",
};

constexpr float kAlphaThreshold = 1e-4f;
constexpr int kCropMargin = 8;
constexpr int kAutoCropTriggerMargin = 16;

struct RawFloatImage {
    int width = 0;
    int height = 0;
    std::vector<float> rgba; // interleaved RGBA float32, sanitized >= 0, finite
};

bool loadSingleExr(const std::string& path, RawFloatImage& out, std::string* errorOut) {
    EXRVersion exrVersion;
    int ret = ParseEXRVersionFromFile(&exrVersion, path.c_str());
    if (ret != TINYEXR_SUCCESS) {
        if (errorOut) *errorOut = "Invalid EXR file: " + path;
        return false;
    }
    if (exrVersion.multipart) {
        if (errorOut) *errorOut = "Multipart EXR not supported: " + path;
        return false;
    }

    EXRHeader exrHeader;
    InitEXRHeader(&exrHeader);
    const char* err = nullptr;
    ret = ParseEXRHeaderFromFile(&exrHeader, &exrVersion, path.c_str(), &err);
    if (ret != TINYEXR_SUCCESS) {
        if (errorOut) {
            *errorOut = "Failed to parse EXR header for " + path + (err ? (std::string(": ") + err) : "");
        }
        if (err) FreeEXRErrorMessage(err);
        return false;
    }

    // Request all channels as 32-bit float so both HALF and FLOAT EXRs load uniformly.
    for (int i = 0; i < exrHeader.num_channels; ++i) {
        if (exrHeader.pixel_types[i] == TINYEXR_PIXELTYPE_HALF) {
            exrHeader.requested_pixel_types[i] = TINYEXR_PIXELTYPE_FLOAT;
        }
    }

    EXRImage exrImage;
    InitEXRImage(&exrImage);
    ret = LoadEXRImageFromFile(&exrImage, &exrHeader, path.c_str(), &err);
    if (ret != TINYEXR_SUCCESS) {
        if (errorOut) {
            *errorOut = "Failed to decode EXR " + path + (err ? (std::string(": ") + err) : "");
        }
        if (err) FreeEXRErrorMessage(err);
        FreeEXRHeader(&exrHeader);
        return false;
    }

    int idxR = -1, idxG = -1, idxB = -1, idxA = -1;
    for (int i = 0; i < exrHeader.num_channels; ++i) {
        const std::string cname(exrHeader.channels[i].name);
        if (cname == "R") idxR = i;
        else if (cname == "G") idxG = i;
        else if (cname == "B") idxB = i;
        else if (cname == "A") idxA = i;
    }

    if (idxR < 0 || idxG < 0 || idxB < 0) {
        if (errorOut) *errorOut = "EXR missing RGB channels: " + path;
        FreeEXRImage(&exrImage);
        FreeEXRHeader(&exrHeader);
        return false;
    }

    const int w = exrImage.width;
    const int h = exrImage.height;
    const size_t numPixels = static_cast<size_t>(w) * static_cast<size_t>(h);
    out.width = w;
    out.height = h;
    out.rgba.resize(numPixels * 4);

    auto sanitize = [](float v) -> float {
        if (!std::isfinite(v) || v < 0.0f) return 0.0f;
        return v;
    };

    const float* chR = reinterpret_cast<const float*>(exrImage.images[idxR]);
    const float* chG = reinterpret_cast<const float*>(exrImage.images[idxG]);
    const float* chB = reinterpret_cast<const float*>(exrImage.images[idxB]);
    const float* chA = (idxA >= 0) ? reinterpret_cast<const float*>(exrImage.images[idxA]) : nullptr;

    for (size_t i = 0; i < numPixels; ++i) {
        out.rgba[i * 4 + 0] = sanitize(chR[i]);
        out.rgba[i * 4 + 1] = sanitize(chG[i]);
        out.rgba[i * 4 + 2] = sanitize(chB[i]);
        float a = chA ? sanitize(chA[i]) : 1.0f;
        out.rgba[i * 4 + 3] = std::min(1.0f, a);
    }

    FreeEXRImage(&exrImage);
    FreeEXRHeader(&exrHeader);
    return true;
}

std::string canonicalizePath(const std::string& dir) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path p(dir);
    fs::path canon = fs::weakly_canonical(p, ec);
    return ec ? p.lexically_normal().string() : canon.string();
}

std::mutex& cacheMutex() {
    static std::mutex m;
    return m;
}

std::unordered_map<std::string, std::shared_ptr<const TubeAssetSet>>& cacheMap() {
    static std::unordered_map<std::string, std::shared_ptr<const TubeAssetSet>> map;
    return map;
}

} // namespace

std::string resolveBundledAssetsDir() {
    namespace fs = std::filesystem;
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(&resolveBundledAssetsDir), &info) != 0 && info.dli_fname) {
        fs::path binPath(info.dli_fname);
        // Contents/MacOS/NixieTube.ofx -> Contents/Resources/assets
        fs::path resAssets = binPath.parent_path().parent_path() / "Resources" / "assets";
        std::error_code ec;
        if (fs::is_directory(resAssets, ec) && fs::is_regular_file(resAssets / "base_off.exr", ec)) {
            return canonicalizePath(resAssets.string());
        }
    }
    return {};
}

std::shared_ptr<TubeAssetSet> loadAssetSetFromDir(const std::string& dir,
                                                  std::string* errorOut,
                                                  bool autoCrop) {
    namespace fs = std::filesystem;
    if (dir.empty()) {
        if (errorOut) *errorOut = "Empty asset directory path";
        return nullptr;
    }

    std::error_code ec;
    fs::path dirPath(dir);
    if (!fs::is_directory(dirPath, ec)) {
        if (errorOut) *errorOut = "Asset directory does not exist: " + dir;
        return nullptr;
    }

    std::array<RawFloatImage, kNumAssetLayers> rawLayers;
    int srcW = 0;
    int srcH = 0;

    for (int i = 0; i < kNumAssetLayers; ++i) {
        fs::path filePath = dirPath / kLayerFileNames[i];
        if (!fs::is_regular_file(filePath, ec)) {
            if (errorOut) *errorOut = "Missing required EXR file: " + filePath.string();
            return nullptr;
        }
        if (!loadSingleExr(filePath.string(), rawLayers[i], errorOut)) {
            return nullptr;
        }
        if (i == 0) {
            srcW = rawLayers[i].width;
            srcH = rawLayers[i].height;
        } else if (rawLayers[i].width != srcW || rawLayers[i].height != srcH) {
            if (errorOut) *errorOut = "EXR dimension mismatch in " + filePath.string();
            return nullptr;
        }
    }

    int cropX0 = 0;
    int cropY0 = 0;
    int cropX1 = srcW - 1;
    int cropY1 = srcH - 1;

    if (autoCrop) {
        int minX = srcW;
        int maxX = -1;
        int minY = srcH;
        int maxY = -1;
        for (int i = 0; i < kNumAssetLayers; ++i) {
            const auto& rgba = rawLayers[i].rgba;
            for (int y = 0; y < srcH; ++y) {
                const size_t rowBase = static_cast<size_t>(y) * static_cast<size_t>(srcW) * 4;
                bool rowHit = false;
                for (int x = 0; x < srcW; ++x) {
                    if (rgba[rowBase + static_cast<size_t>(x) * 4 + 3] > kAlphaThreshold) {
                        rowHit = true;
                        if (x < minX) minX = x;
                        if (x > maxX) maxX = x;
                    }
                }
                if (rowHit) {
                    if (y < minY) minY = y;
                    if (y > maxY) maxY = y;
                }
            }
        }

        if (maxX >= minX && maxY >= minY) {
            const int leftMargin = minX;
            const int rightMargin = (srcW - 1) - maxX;
            const int topMargin = minY;
            const int bottomMargin = (srcH - 1) - maxY;
            if (leftMargin > kAutoCropTriggerMargin ||
                rightMargin > kAutoCropTriggerMargin ||
                topMargin > kAutoCropTriggerMargin ||
                bottomMargin > kAutoCropTriggerMargin) {
                cropX0 = std::max(0, minX - kCropMargin);
                cropY0 = std::max(0, minY - kCropMargin);
                cropX1 = std::min(srcW - 1, maxX + kCropMargin);
                cropY1 = std::min(srcH - 1, maxY + kCropMargin);
            }
        }
    }

    const int outW = cropX1 - cropX0 + 1;
    const int outH = cropY1 - cropY0 + 1;

    auto set = std::make_shared<TubeAssetSet>();
    set->width = outW;
    set->height = outH;
    set->sourceDir = canonicalizePath(dir);

    const size_t outFloats = static_cast<size_t>(outW) * static_cast<size_t>(outH) * 4;
    for (int i = 0; i < kNumAssetLayers; ++i) {
        set->layersHalf[i].resize(outFloats);
        const auto& src = rawLayers[i].rgba;
        auto& dst = set->layersHalf[i];
        for (int y = 0; y < outH; ++y) {
            const int sy = cropY0 + y;
            const size_t srcRow = (static_cast<size_t>(sy) * static_cast<size_t>(srcW) + static_cast<size_t>(cropX0)) * 4;
            const size_t dstRow = static_cast<size_t>(y) * static_cast<size_t>(outW) * 4;
            for (int x = 0; x < outW * 4; ++x) {
                dst[dstRow + static_cast<size_t>(x)] = floatToHalf(src[srcRow + static_cast<size_t>(x)]);
            }
        }
    }

    // Attempt to load the 4 optional NE-2 separator EXR plates from the same directory.
    bool allSepExist = true;
    for (int i = 0; i < kNumSepLayers; ++i) {
        if (!fs::is_regular_file(dirPath / kSepFileNames[i], ec)) {
            allSepExist = false;
            break;
        }
    }

    if (allSepExist) {
        std::array<RawFloatImage, kNumSepLayers> rawSeps;
        bool sepLoadOk = true;
        int sepSrcW = 0;
        int sepSrcH = 0;
        for (int i = 0; i < kNumSepLayers; ++i) {
            fs::path filePath = dirPath / kSepFileNames[i];
            std::string sepErr;
            if (!loadSingleExr(filePath.string(), rawSeps[i], &sepErr)) {
                sepLoadOk = false;
                break;
            }
            if (i == 0) {
                sepSrcW = rawSeps[i].width;
                sepSrcH = rawSeps[i].height;
            } else if (rawSeps[i].width != sepSrcW || rawSeps[i].height != sepSrcH) {
                sepLoadOk = false;
                break;
            }
        }

        if (sepLoadOk && sepSrcW > 0 && sepSrcH > 0) {
            int sx0 = 0;
            int sx1 = sepSrcW - 1;
            int sy0 = 0;
            int sy1 = sepSrcH - 1;

            // If separator EXRs match the uncropped source height, reuse the exact digit vertical crop [cropY0..cropY1]
            // and crop horizontally around the separator alpha bbox when wide margins exist.
            if (sepSrcH == srcH) {
                sy0 = cropY0;
                sy1 = cropY1;
            }

            if (autoCrop) {
                int minX = sepSrcW;
                int maxX = -1;
                for (int i = 0; i < kNumSepLayers; ++i) {
                    const auto& rgba = rawSeps[i].rgba;
                    for (int y = sy0; y <= sy1; ++y) {
                        const size_t rowBase = static_cast<size_t>(y) * static_cast<size_t>(sepSrcW) * 4;
                        for (int x = 0; x < sepSrcW; ++x) {
                            if (rgba[rowBase + static_cast<size_t>(x) * 4 + 3] > kAlphaThreshold) {
                                if (x < minX) minX = x;
                                if (x > maxX) maxX = x;
                            }
                        }
                    }
                }
                if (maxX >= minX) {
                    const int leftMargin = minX;
                    const int rightMargin = (sepSrcW - 1) - maxX;
                    if (leftMargin > kAutoCropTriggerMargin || rightMargin > kAutoCropTriggerMargin) {
                        sx0 = std::max(0, minX - kCropMargin);
                        sx1 = std::min(sepSrcW - 1, maxX + kCropMargin);
                    }
                }
            }

            const int sepOutW = sx1 - sx0 + 1;
            const int sepOutH = sy1 - sy0 + 1;
            const size_t sepFloats = static_cast<size_t>(sepOutW) * static_cast<size_t>(sepOutH) * 4;
            set->sepWidth = sepOutW;
            set->sepHeight = sepOutH;
            set->hasSeparators = true;
            for (int i = 0; i < kNumSepLayers; ++i) {
                set->sepLayersHalf[i].resize(sepFloats);
                const auto& src = rawSeps[i].rgba;
                auto& dst = set->sepLayersHalf[i];
                for (int y = 0; y < sepOutH; ++y) {
                    const int sy = sy0 + y;
                    const size_t srcRow = (static_cast<size_t>(sy) * static_cast<size_t>(sepSrcW) + static_cast<size_t>(sx0)) * 4;
                    const size_t dstRow = static_cast<size_t>(y) * static_cast<size_t>(sepOutW) * 4;
                    for (int x = 0; x < sepOutW * 4; ++x) {
                        dst[dstRow + static_cast<size_t>(x)] = floatToHalf(src[srcRow + static_cast<size_t>(x)]);
                    }
                }
            }
        }
    }

    set->cacheKey = set->sourceDir + ":" + std::to_string(outW) + "x" + std::to_string(outH) +
                    (set->hasSeparators
                         ? (":sep" + std::to_string(set->sepWidth) + "x" + std::to_string(set->sepHeight))
                         : ":nosep");
    return set;
}

AssetCache& AssetCache::instance() {
    static AssetCache inst;
    return inst;
}

std::shared_ptr<const TubeAssetSet> AssetCache::getOrLoadSingle(const std::string& dir, std::string* errorOut) {
    const std::string key = canonicalizePath(dir);
    {
        std::lock_guard<std::mutex> lock(cacheMutex());
        auto it = cacheMap().find(key);
        if (it != cacheMap().end()) {
            return it->second;
        }
    }

    auto loaded = loadAssetSetFromDir(dir, errorOut, true);
    if (!loaded) {
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(cacheMutex());
    auto& slot = cacheMap()[key];
    if (!slot) {
        slot = loaded;
    }
    return slot;
}

std::shared_ptr<const TubeAssetSet> AssetCache::getOrLoad(const std::string& customDir,
                                                          const std::string& bundledDir,
                                                          bool* usedFallbackOut,
                                                          std::string* errorOut) {
    if (usedFallbackOut) *usedFallbackOut = false;

    if (!customDir.empty()) {
        std::string customErr;
        auto customSet = getOrLoadSingle(customDir, &customErr);
        if (customSet) {
            // If custom folder only provided the 11 digit EXRs, supplement separators from bundled assets.
            if (!customSet->hasSeparators) {
                const std::string fallbackDir = bundledDir.empty() ? resolveBundledAssetsDir() : bundledDir;
                if (!fallbackDir.empty()) {
                    const std::string mergedKey = canonicalizePath(customDir) + "+bundledSep:" + canonicalizePath(fallbackDir);
                    {
                        std::lock_guard<std::mutex> lock(cacheMutex());
                        auto it = cacheMap().find(mergedKey);
                        if (it != cacheMap().end()) {
                            return it->second;
                        }
                    }
                    auto bundledSet = getOrLoadSingle(fallbackDir, nullptr);
                    if (bundledSet && bundledSet->hasSeparators) {
                        auto merged = std::make_shared<TubeAssetSet>(*customSet);
                        merged->sepWidth = bundledSet->sepWidth;
                        merged->sepHeight = bundledSet->sepHeight;
                        merged->hasSeparators = true;
                        merged->sepLayersHalf = bundledSet->sepLayersHalf;
                        merged->cacheKey = mergedKey + ":" + std::to_string(merged->width) + "x" + std::to_string(merged->height);
                        std::lock_guard<std::mutex> lock(cacheMutex());
                        auto& slot = cacheMap()[mergedKey];
                        if (!slot) slot = merged;
                        return slot;
                    }
                }
            }
            return customSet;
        }
        if (usedFallbackOut) *usedFallbackOut = true;
        if (errorOut) *errorOut = customErr;
    }

    const std::string fallbackDir = bundledDir.empty() ? resolveBundledAssetsDir() : bundledDir;
    if (fallbackDir.empty()) {
        if (errorOut && errorOut->empty()) {
            *errorOut = "Bundled assets directory could not be resolved";
        }
        return nullptr;
    }

    std::string bundledErr;
    auto bundledSet = getOrLoadSingle(fallbackDir, &bundledErr);
    if (!bundledSet && errorOut) {
        *errorOut = bundledErr;
    }
    return bundledSet;
}

void AssetCache::clear() {
    std::lock_guard<std::mutex> lock(cacheMutex());
    cacheMap().clear();
}

size_t AssetCache::cachedCount() const {
    std::lock_guard<std::mutex> lock(cacheMutex());
    return cacheMap().size();
}

} // namespace nixie
