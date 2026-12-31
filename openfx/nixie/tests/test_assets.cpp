#include "AssetLoader.h"

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <thread>
#include <vector>

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (!(cond)) {                                                                      \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond << "\n";   \
            return 1;                                                                       \
        }                                                                                   \
    } while (0)

int main() {
    namespace fs = std::filesystem;

    const std::string bundledDir = NIXIE_TEST_BUNDLED_ASSETS_DIR;
    const std::string sourceDir = NIXIE_TEST_SOURCE_ASSETS_DIR;

    nixie::AssetCache::instance().clear();

    // 1. Load bundled pre-cropped assets (11 digits + 4 NE-2 separators)
    bool usedFallback = false;
    std::string err;
    auto bundled = nixie::AssetCache::instance().getOrLoad("", bundledDir, &usedFallback, &err);
    CHECK(bundled != nullptr);
    CHECK(bundled->valid());
    CHECK(!usedFallback);
    CHECK(bundled->width > 600 && bundled->width < 700);
    CHECK(bundled->height > 1950 && bundled->height < 2050);
    CHECK(bundled->hasSeparators);
    CHECK(bundled->sepWidth > 140 && bundled->sepWidth < 220);
    CHECK(bundled->sepHeight == bundled->height);
    CHECK(nixie::AssetCache::instance().cachedCount() == 1);

    // Check peak radiance on delta_0 (layer 1) and colon_delta (sep layer 1) are preserved
    float maxR = 0.0f;
    for (size_t i = 0; i < bundled->layersHalf[1].size(); i += 4) {
        float r = nixie::halfToFloat(bundled->layersHalf[1][i]);
        CHECK(std::isfinite(r) && r >= 0.0f);
        if (r > maxR) maxR = r;
    }
    CHECK(maxR > 25.0f && maxR < 32.0f);

    float maxColonR = 0.0f;
    for (size_t i = 0; i < bundled->sepLayersHalf[1].size(); i += 4) {
        float r = nixie::halfToFloat(bundled->sepLayersHalf[1][i]);
        CHECK(std::isfinite(r) && r >= 0.0f);
        if (r > maxColonR) maxColonR = r;
    }
    CHECK(maxColonR > 40.0f && maxColonR < 55.0f);

    // 2. Cache hit returns identical pointer
    auto bundledAgain = nixie::AssetCache::instance().getOrLoad("", bundledDir, &usedFallback, &err);
    CHECK(bundledAgain.get() == bundled.get());
    CHECK(nixie::AssetCache::instance().cachedCount() == 1);

    // 3. Missing custom directory falls back cleanly to bundled assets
    auto missingFallback = nixie::AssetCache::instance().getOrLoad("/nonexistent/nixie/assets/path", bundledDir, &usedFallback, &err);
    CHECK(missingFallback != nullptr);
    CHECK(usedFallback);
    CHECK(missingFallback.get() == bundled.get());

    // 4. Incomplete custom directory (only base_off.exr) falls back cleanly
    fs::path tmpIncomplete = fs::temp_directory_path() / "nixie_test_incomplete_assets";
    fs::remove_all(tmpIncomplete);
    fs::create_directories(tmpIncomplete);
    fs::copy_file(fs::path(bundledDir) / "base_off.exr", tmpIncomplete / "base_off.exr");

    auto incompleteFallback = nixie::AssetCache::instance().getOrLoad(tmpIncomplete.string(), bundledDir, &usedFallback, &err);
    CHECK(incompleteFallback != nullptr);
    CHECK(usedFallback);
    CHECK(incompleteFallback.get() == bundled.get());
    fs::remove_all(tmpIncomplete);

    // 5. Uncropped custom directory (../assets) auto-crops digits + separators to match bundled dimensions
    auto customAutoCropped = nixie::AssetCache::instance().getOrLoad(sourceDir, bundledDir, &usedFallback, &err);
    CHECK(customAutoCropped != nullptr);
    CHECK(!usedFallback);
    CHECK(customAutoCropped->width == bundled->width);
    CHECK(customAutoCropped->height == bundled->height);
    CHECK(customAutoCropped->hasSeparators);
    CHECK(customAutoCropped->sepWidth == bundled->sepWidth);
    CHECK(customAutoCropped->sepHeight == bundled->sepHeight);
    CHECK(nixie::AssetCache::instance().cachedCount() == 2);

    // 5b. Digit-only 11-file custom directory loads custom digits and supplements bundled separators
    fs::path tmpDigitsOnly = fs::temp_directory_path() / "nixie_test_digits_only_assets";
    fs::remove_all(tmpDigitsOnly);
    fs::create_directories(tmpDigitsOnly);
    fs::copy_file(fs::path(bundledDir) / "base_off.exr", tmpDigitsOnly / "base_off.exr");
    for (int d = 0; d < 10; ++d) {
        std::string fn = "delta_" + std::to_string(d) + ".exr";
        fs::copy_file(fs::path(bundledDir) / fn, tmpDigitsOnly / fn);
    }
    auto digitsOnlyCustom = nixie::AssetCache::instance().getOrLoad(tmpDigitsOnly.string(), bundledDir, &usedFallback, &err);
    CHECK(digitsOnlyCustom != nullptr);
    CHECK(!usedFallback);
    CHECK(digitsOnlyCustom->hasSeparators);
    CHECK(digitsOnlyCustom->sepWidth == bundled->sepWidth);
    CHECK(digitsOnlyCustom->sepHeight == bundled->sepHeight);
    fs::remove_all(tmpDigitsOnly);

    // 6. Concurrent thread-safe cache access
    nixie::AssetCache::instance().clear();
    std::vector<std::thread> threads;
    std::vector<std::shared_ptr<const nixie::TubeAssetSet>> results(4);
    for (int t = 0; t < 4; ++t) {
        threads.emplace_back([&, t]() {
            results[t] = nixie::AssetCache::instance().getOrLoad("", bundledDir);
        });
    }
    for (auto& th : threads) th.join();
    CHECK(results[0] != nullptr);
    for (int t = 1; t < 4; ++t) {
        CHECK(results[t].get() == results[0].get());
    }
    CHECK(nixie::AssetCache::instance().cachedCount() == 1);

    std::cout << "test_assets PASSED (cropped " << bundled->width << "x" << bundled->height
              << ", delta_0 peak R=" << maxR << ")\n";
    return 0;
}
