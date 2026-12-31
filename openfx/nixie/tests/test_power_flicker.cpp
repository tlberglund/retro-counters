#include "PowerFlicker.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

void check(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        std::exit(1);
    }
}

void checkNear(double a, double b, double eps, const char* msg) {
    if (std::abs(a - b) > eps) {
        std::fprintf(stderr, "FAIL: %s (got %.6f, expected %.6f)\n", msg, a, b);
        std::exit(1);
    }
}

nixie::ParamTrack powerKeyframes(std::vector<nixie::Keyframe> kfs) {
    nixie::ParamTrack tr;
    tr.keyframes = std::move(kfs);
    tr.constantValue = tr.keyframes.empty() ? 1.0 : tr.keyframes.front().value;
    return tr;
}

void testWarmupAndSputter() {
    auto power = powerKeyframes({{0.0, 0.0}, {24.0, 1.0}});

    // Smooth monotonic warmup when Ignition Sputter == 0
    nixie::PowerFlickerConfig smooth;
    smooth.warmupDuration = 18.0;
    smooth.cooldownDuration = 18.0;
    smooth.tubeStagger = 0.0;
    smooth.ignitionSputter = 0.0;
    smooth.steadyFlicker = 0.0;
    smooth.agingGrit = 0.0;

    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(smooth, power, 0, 4, 23.0, 24.0), 0.0, 1e-6, "off before warmup");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(smooth, power, 0, 4, 24.0, 24.0), 0.0, 1e-6, "starts at 0 on power-on frame");

    float prev = 0.0f;
    for (int f = 24; f <= 42; ++f) {
        float m = nixie::PowerFlickerEngine::evaluateSlotMultiplier(smooth, power, 0, 4, static_cast<double>(f), 24.0);
        check(m >= prev - 1e-6f, "sputter=0 warmup is monotonically non-decreasing");
        prev = m;
    }
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(smooth, power, 0, 4, 42.0, 24.0), 1.0, 1e-5, "settled at 1.0 at end of warmup");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(smooth, power, 0, 4, 60.0, 24.0), 1.0, 1e-6, "stays 1.0 after warmup");

    // Warmup with Ignition Sputter == 0.7: exhibits non-monotonic dips + ionization overshoot > 1.0, then exact 1.0 after warmup
    nixie::PowerFlickerConfig sput = smooth;
    sput.ignitionSputter = 0.7;

    bool sawDip = false;
    bool sawOvershoot = false;
    float last = 0.0f;
    for (int step = 0; step <= 180; ++step) {
        double f = 24.0 + 18.0 * (static_cast<double>(step) / 180.0);
        float m = nixie::PowerFlickerEngine::evaluateSlotMultiplier(sput, power, 0, 4, f, 24.0);
        if (f > 25.0 && f < 40.0 && m < last - 1e-3f) sawDip = true;
        if (m > 1.01f) sawOvershoot = true;
        last = m;
    }
    check(sawDip, "ignition sputter creates strike fluctuations during warmup");
    check(sawOvershoot, "ignition sputter creates subtle ionization overshoot > 1.0");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(sput, power, 0, 4, 42.0, 24.0), 1.0, 1e-5, "sputter ends cleanly at 1.0");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(sput, power, 0, 4, 50.0, 24.0), 1.0, 1e-6, "sputter does not affect steady state");
}

void testExponentialCooldown() {
    auto power = powerKeyframes({{0.0, 1.0}, {100.0, 0.0}});
    nixie::PowerFlickerConfig cfg;
    cfg.warmupDuration = 12.0;
    cfg.cooldownDuration = 24.0;
    cfg.tubeStagger = 0.0;
    cfg.ignitionSputter = 0.7; // Must NOT affect cooldown
    cfg.steadyFlicker = 0.0;
    cfg.agingGrit = 0.0;

    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 4, 99.0, 24.0), 1.0, 1e-6, "steady 1.0 before power-off");
    const float mid = nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 4, 112.0, 24.0);
    check(mid > 0.01f && mid < 0.5f, "exponential cooldown midpoint is strictly < 0.5 and > 0");
    const float tail = nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 4, 120.0, 24.0);
    check(tail > 0.0f && tail < mid, "cooldown tail remains smoothly > 0 before completion");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 4, 124.0, 24.0), 0.0, 1e-6, "cooldown reaches exact 0.0 at completion");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 4, 150.0, 24.0), 0.0, 1e-6, "stays 0.0 after cooldown");

    // Monotonic decay throughout cooldown (no sputter during cooldown)
    float prev = 1.0f;
    for (int f = 100; f <= 124; ++f) {
        float m = nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 4, static_cast<double>(f), 24.0);
        check(m <= prev + 1e-6f, "cooldown decays monotonically");
        prev = m;
    }
}

void testZeroDurationInstantSwitching() {
    auto powerOn = powerKeyframes({{0.0, 0.0}, {24.0, 1.0}});
    nixie::PowerFlickerConfig cfg;
    cfg.warmupDuration = 0.0;
    cfg.cooldownDuration = 0.0;
    cfg.tubeStagger = 0.0;
    cfg.steadyFlicker = 0.0;
    cfg.agingGrit = 0.0;

    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, powerOn, 0, 4, 23.0, 24.0), 0.0, 1e-6, "instant on: 0 before f=24");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, powerOn, 0, 4, 24.0, 24.0), 1.0, 1e-6, "instant on: 1.0 at f=24");

    auto powerOff = powerKeyframes({{0.0, 1.0}, {100.0, 0.0}});
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, powerOff, 0, 4, 99.0, 24.0), 1.0, 1e-6, "instant off: 1 before f=100");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, powerOff, 0, 4, 100.0, 24.0), 0.0, 1e-6, "instant off: 0.0 at f=100");
}

void testStaggerOrders() {
    auto power = powerKeyframes({{0.0, 0.0}, {24.0, 1.0}});
    nixie::PowerFlickerConfig cfg;
    cfg.warmupDuration = 12.0;
    cfg.tubeStagger = 6.0;
    cfg.ignitionSputter = 0.0;
    cfg.steadyFlicker = 0.0;

    // LeftToRight: offsets 0, 2, 4, 6
    cfg.staggerOrder = nixie::StaggerOrder::LeftToRight;
    checkNear(nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 0, 4, 24.0), 0.0, 1e-6, "L->R slot 0 offset 0");
    checkNear(nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 1, 4, 24.0), 2.0, 1e-6, "L->R slot 1 offset 2");
    checkNear(nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 2, 4, 24.0), 4.0, 1e-6, "L->R slot 2 offset 4");
    checkNear(nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 3, 4, 24.0), 6.0, 1e-6, "L->R slot 3 offset 6");
    auto mLR = nixie::PowerFlickerEngine::evaluateMultipliers(cfg, power, 4, 30.0, 24.0);
    check(mLR[0] > mLR[1] && mLR[1] > mLR[2] && mLR[2] > mLR[3], "L->R tube 0 warmest, tube 3 coolest at f=30");

    // RightToLeft: offsets 6, 4, 2, 0
    cfg.staggerOrder = nixie::StaggerOrder::RightToLeft;
    auto mRL = nixie::PowerFlickerEngine::evaluateMultipliers(cfg, power, 4, 30.0, 24.0);
    check(mRL[3] > mRL[2] && mRL[2] > mRL[1] && mRL[1] > mRL[0], "R->L tube 3 warmest, tube 0 coolest at f=30");

    // RandomBreakdown: deterministic, bounded in [0, 6], distinct across tubes
    cfg.staggerOrder = nixie::StaggerOrder::RandomBreakdown;
    cfg.flickerSeed = 42;
    double r0 = nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 0, 4, 24.0);
    double r1 = nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 1, 4, 24.0);
    double r2 = nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 2, 4, 24.0);
    double r3 = nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 3, 4, 24.0);
    check(r0 >= 0.0 && r0 <= 6.0 && r1 >= 0.0 && r1 <= 6.0 && r2 >= 0.0 && r2 <= 6.0 && r3 >= 0.0 && r3 <= 6.0,
          "RandomBreakdown offsets in [0, tubeStagger]");
    check(r0 != r1 && r1 != r2 && r2 != r3, "RandomBreakdown offsets differ per tube");
    checkNear(r0, nixie::PowerFlickerEngine::computeStaggerOffsetFrames(cfg, 0, 4, 24.0), 1e-9, "RandomBreakdown deterministic");
}

void testProceduralFlickerGritAndUnlitZero() {
    auto powerOn = nixie::ParamTrack::constant(1.0);
    auto powerOff = nixie::ParamTrack::constant(0.0);

    // Zero flicker identity
    nixie::PowerFlickerConfig zero;
    zero.steadyFlicker = 0.0;
    zero.agingGrit = 0.0;
    for (int f = 0; f < 48; ++f) {
        auto m = nixie::PowerFlickerEngine::evaluateMultipliers(zero, powerOn, 4, static_cast<double>(f), 24.0);
        for (int i = 0; i < 4; ++i) {
            checkNear(m[i], 1.0, 1e-6, "zero flicker preserves exact 1.0");
        }
    }

    // Steady flicker varies across time and independently across tubes
    nixie::PowerFlickerConfig steady = zero;
    steady.steadyFlicker = 0.6;
    steady.flickerSpeed = 1.2;
    steady.flickerSeed = 7;

    auto m42 = nixie::PowerFlickerEngine::evaluateMultipliers(steady, powerOn, 4, 42.0, 24.0);
    auto m43 = nixie::PowerFlickerEngine::evaluateMultipliers(steady, powerOn, 4, 43.0, 24.0);
    check(std::abs(m42[0] - m42[1]) > 1e-4f, "adjacent tubes flicker independently");
    check(std::abs(m42[0] - m43[0]) > 1e-4f, "steady flicker varies frame to frame");
    for (int i = 0; i < 4; ++i) {
        check(m42[i] >= 0.5f && m42[i] <= 1.5f, "steady flicker bounded nicely");
    }

    // Aging grit produces occasional brief dips below 0.85 over 10 seconds
    nixie::PowerFlickerConfig gritCfg = zero;
    gritCfg.agingGrit = 0.8;
    gritCfg.flickerSeed = 11;
    bool sawGritDip = false;
    bool sawCleanOne = false;
    for (int f = 0; f < 240; ++f) {
        float m = nixie::PowerFlickerEngine::evaluateSlotMultiplier(gritCfg, powerOn, 0, 4, static_cast<double>(f), 24.0);
        if (m < 0.85f) sawGritDip = true;
        if (std::abs(m - 1.0f) < 1e-6f) sawCleanOne = true;
    }
    check(sawGritDip && sawCleanOne, "aging grit produces sparse micro-dips while mostly steady at 1.0");

    // Unlit/blank and powered-off tubes remain strictly 0.0 even with max flicker & grit
    nixie::PowerFlickerConfig maxF = zero;
    maxF.steadyFlicker = 1.0;
    maxF.agingGrit = 1.0;
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(maxF, powerOff, 0, 4, 42.0, 24.0), 0.0, 1e-6,
              "powered-off tube stays strictly 0.0 with max flicker");

    nixie::TubeWeights tw;
    tw.activeDigitCount = 4;
    tw.weights[0].fill(0.0f); // blank leading zero
    tw.weights[1][5] = 1.0f;
    nixie::PowerFlickerEngine::applyToWeights(tw, maxF, powerOn, 42.0, 24.0);
    for (int d = 0; d < nixie::kNumDigits; ++d) {
        checkNear(tw.weights[0][d], 0.0, 1e-6, "blank tube stays strictly 0.0 after applyToWeights");
    }
    check(tw.weights[1][5] > 0.0f, "lit tube stays illuminated after applyToWeights");
}

void testMidWarmupPowerOffContinuityAndDeterminism() {
    // Power turns ON at f=24, then back OFF mid-warmup at f=34
    auto power = powerKeyframes({{0.0, 0.0}, {24.0, 1.0}, {34.0, 0.0}});
    nixie::PowerFlickerConfig cfg;
    cfg.warmupDuration = 20.0;
    cfg.cooldownDuration = 20.0;
    cfg.tubeStagger = 0.0;
    cfg.ignitionSputter = 0.0;
    cfg.steadyFlicker = 0.0;
    cfg.agingGrit = 0.0;

    const float at33_9 = nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 1, 33.99, 24.0);
    const float at34_0 = nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 1, 34.0,  24.0);
    const float at34_1 = nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 1, 34.01, 24.0);
    check(at34_0 > 0.2f && at34_0 < 0.8f, "partial warmup level at reversal frame");
    checkNear(at33_9, at34_0, 0.02, "continuous approaching mid-warmup power-off");
    checkNear(at34_0, at34_1, 0.02, "continuous immediately after mid-warmup power-off (no pop to 1.0 or 0.0)");
    check(at34_1 <= at34_0 + 1e-5f, "decays downward after mid-warmup power-off");

    // Smooth monotonic decay all the way to 0 without any lookback discontinuity
    float prev = at34_0;
    for (int f = 35; f <= 60; ++f) {
        float m = nixie::PowerFlickerEngine::evaluateSlotMultiplier(cfg, power, 0, 1, static_cast<double>(f), 24.0);
        check(m <= prev + 1e-5f, "monotonic smooth cooldown after mid-warmup reversal");
        prev = m;
    }
    checkNear(prev, 0.0, 1e-6, "reaches 0.0 cleanly");

    // Seconds duration units: 0.5s @ 24fps == 12 frames
    auto pSec = powerKeyframes({{0.0, 0.0}, {10.0, 1.0}});
    nixie::PowerFlickerConfig secCfg = cfg;
    secCfg.durationUnits = nixie::FadeUnits::Seconds;
    secCfg.warmupDuration = 0.5; // 12 frames at 24 fps
    check(nixie::PowerFlickerEngine::evaluateSlotMultiplier(secCfg, pSec, 0, 1, 16.0, 24.0) < 0.99f, "0.5s warmup still rising at f=16");
    checkNear(nixie::PowerFlickerEngine::evaluateSlotMultiplier(secCfg, pSec, 0, 1, 22.0, 24.0), 1.0, 1e-5, "0.5s warmup finished at f=22");

    // Random-access determinism across scrambled frames
    nixie::PowerFlickerConfig det = cfg;
    det.ignitionSputter = 0.6;
    det.steadyFlicker = 0.5;
    det.agingGrit = 0.4;
    det.tubeStagger = 5.0;
    det.staggerOrder = nixie::StaggerOrder::RandomBreakdown;
    const std::vector<double> seq = {20, 25, 30, 34, 38, 42, 48, 55};
    const std::vector<double> scr = {55, 34, 20, 42, 25, 48, 30, 38};
    std::vector<std::array<float, nixie::kMaxSlots>> ref;
    for (double f : seq) {
        ref.push_back(nixie::PowerFlickerEngine::evaluateMultipliers(det, power, 4, f, 24.0));
    }
    for (double f : scr) {
        size_t idx = 0;
        while (seq[idx] != f) ++idx;
        auto got = nixie::PowerFlickerEngine::evaluateMultipliers(det, power, 4, f, 24.0);
        for (int i = 0; i < 4; ++i) {
            checkNear(got[i], ref[idx][i], 1e-6, "random-access matches sequential bit-for-bit");
        }
    }
}

} // namespace

int main() {
    testWarmupAndSputter();
    testExponentialCooldown();
    testZeroDurationInstantSwitching();
    testStaggerOrders();
    testProceduralFlickerGritAndUnlitZero();
    testMidWarmupPowerOffContinuityAndDeterminism();
    std::printf("PASS: test_power_flicker\n");
    return 0;
}
