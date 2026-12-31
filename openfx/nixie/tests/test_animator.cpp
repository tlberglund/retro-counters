#include "DigitAnimator.h"

#include <cmath>
#include <iostream>

#define CHECK(cond)                                                                         \
    do {                                                                                    \
        if (!(cond)) {                                                                      \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " #cond << "\n";   \
            return 1;                                                                       \
        }                                                                                   \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                               \
    do {                                                                                    \
        if (std::abs((a) - (b)) > (eps)) {                                                  \
            std::cerr << "FAIL [" << __FILE__ << ":" << __LINE__ << "]: " << (a)            \
                      << " != " << (b) << " (eps=" << (eps) << ")\n";                       \
            return 1;                                                                       \
        }                                                                                   \
    } while (0)

using namespace nixie;

int main() {
    // 1. Leading zeros formatting
    {
        auto dOn = DigitAnimator::formatIntegerDigits(42, 4, true);
        CHECK(dOn[0] == 0 && dOn[1] == 0 && dOn[2] == 4 && dOn[3] == 2);

        auto dOff = DigitAnimator::formatIntegerDigits(42, 4, false);
        CHECK(dOff[0] == -1 && dOff[1] == -1 && dOff[2] == 4 && dOff[3] == 2);

        auto dZeroOff = DigitAnimator::formatIntegerDigits(0, 4, false);
        CHECK(dZeroOff[0] == -1 && dZeroOff[1] == -1 && dZeroOff[2] == -1 && dZeroOff[3] == 0);

        auto dZeroOn = DigitAnimator::formatIntegerDigits(0, 4, true);
        CHECK(dZeroOn[0] == 0 && dZeroOn[1] == 0 && dZeroOn[2] == 0 && dZeroOn[3] == 0);
    }

    // 2. Manual mode: Stepped keyframes vs Interpolated keyframes, plus FadeAlignment modes
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::Manual;
        cfg.digitCount = 4;
        cfg.leadingZeros = false;
        cfg.stepAtKeyframes = true;
        cfg.fadeUnits = FadeUnits::Frames;
        cfg.fadeDuration = 6.0;
        cfg.fadeCurve = FadeCurve::Linear;
        cfg.fadeAlignment = FadeAlignment::FinishAtChange;
        cfg.manualValueTrack.keyframes = {{0.0, 42.0}, {60.0, 1337.0}};
        // Simulate Resolve linear interpolation if evalAt is called
        cfg.manualValueTrack.evalAt = [](double t) {
            if (t <= 0.0) return 42.0;
            if (t >= 60.0) return 1337.0;
            return 42.0 + (1337.0 - 42.0) * (t / 60.0);
        };

        // FinishAtChange (default): fades over [54..60], lands cleanly on 1337 AT keyframe 60!
        auto w54 = DigitAnimator::evaluateWeights(cfg, 54.0, 24.0);
        CHECK_NEAR(w54.weights[0][1], 0.0f, 1e-5f);
        CHECK_NEAR(w54.weights[2][4], 1.0f, 1e-5f);
        CHECK_NEAR(w54.weights[3][2], 1.0f, 1e-5f);

        auto w57 = DigitAnimator::evaluateWeights(cfg, 57.0, 24.0);
        CHECK_NEAR(w57.weights[0][1], 0.5f, 1e-4f);
        CHECK_NEAR(w57.weights[1][3], 0.5f, 1e-4f);
        CHECK_NEAR(w57.weights[2][4], 0.5f, 1e-4f);
        CHECK_NEAR(w57.weights[2][3], 0.5f, 1e-4f);
        CHECK_NEAR(w57.weights[3][2], 0.5f, 1e-4f);
        CHECK_NEAR(w57.weights[3][7], 0.5f, 1e-4f);

        auto w60Finish = DigitAnimator::evaluateWeights(cfg, 60.0, 24.0);
        CHECK_NEAR(w60Finish.weights[0][1], 1.0f, 1e-5f);
        CHECK_NEAR(w60Finish.weights[1][3], 1.0f, 1e-5f);
        CHECK_NEAR(w60Finish.weights[2][3], 1.0f, 1e-5f);
        CHECK_NEAR(w60Finish.weights[2][4], 0.0f, 1e-5f);
        CHECK_NEAR(w60Finish.weights[3][7], 1.0f, 1e-5f);

        // Centered: fades over [57..63], midpoint AT frame 60
        cfg.fadeAlignment = FadeAlignment::Centered;
        auto w60Center = DigitAnimator::evaluateWeights(cfg, 60.0, 24.0);
        CHECK_NEAR(w60Center.weights[2][4], 0.5f, 1e-4f);
        CHECK_NEAR(w60Center.weights[2][3], 0.5f, 1e-4f);
        auto w63Center = DigitAnimator::evaluateWeights(cfg, 63.0, 24.0);
        CHECK_NEAR(w63Center.weights[2][3], 1.0f, 1e-5f);

        // StartAtChange: fades over [60..66], midpoint AT frame 63
        cfg.fadeAlignment = FadeAlignment::StartAtChange;
        auto w59 = DigitAnimator::evaluateWeights(cfg, 59.0, 24.0);
        CHECK_NEAR(w59.weights[0][1], 0.0f, 1e-5f);
        CHECK_NEAR(w59.weights[2][4], 1.0f, 1e-5f);
        CHECK_NEAR(w59.weights[3][2], 1.0f, 1e-5f);

        auto w60 = DigitAnimator::evaluateWeights(cfg, 60.0, 24.0);
        CHECK_NEAR(w60.weights[2][4], 1.0f, 1e-5f);
        CHECK_NEAR(w60.weights[2][3], 0.0f, 1e-5f);

        auto w63 = DigitAnimator::evaluateWeights(cfg, 63.0, 24.0);
        CHECK_NEAR(w63.weights[0][1], 0.5f, 1e-4f);
        CHECK_NEAR(w63.weights[1][3], 0.5f, 1e-4f);
        CHECK_NEAR(w63.weights[2][4], 0.5f, 1e-4f);
        CHECK_NEAR(w63.weights[2][3], 0.5f, 1e-4f);
        CHECK_NEAR(w63.weights[3][2], 0.5f, 1e-4f);
        CHECK_NEAR(w63.weights[3][7], 0.5f, 1e-4f);

        auto w66 = DigitAnimator::evaluateWeights(cfg, 66.0, 24.0);
        CHECK_NEAR(w66.weights[0][1], 1.0f, 1e-5f);
        CHECK_NEAR(w66.weights[1][3], 1.0f, 1e-5f);
        CHECK_NEAR(w66.weights[2][3], 1.0f, 1e-5f);
        CHECK_NEAR(w66.weights[2][4], 0.0f, 1e-5f);
        CHECK_NEAR(w66.weights[3][7], 1.0f, 1e-5f);

        // Random-access determinism: calling frame 63 again gives identical weights
        auto w63Again = DigitAnimator::evaluateWeights(cfg, 63.0, 24.0);
        for (int i = 0; i < 4; ++i) {
            for (int d = 0; d < 10; ++d) {
                CHECK_NEAR(w63.weights[i][d], w63Again.weights[i][d], 1e-6f);
            }
        }

        // Interpolated mode (stepAtKeyframes = false)
        cfg.stepAtKeyframes = false;
        cfg.fadeDuration = 0.0;
        auto dMid = DigitAnimator::evaluateTargetDigits(cfg, 30.0, 24.0);
        // Midpoint of 42 and 1337 = 689.5 -> rounds to 690
        CHECK(dMid[0] == -1 && dMid[1] == 6 && dMid[2] == 9 && dMid[3] == 0);
    }

    // 3. Unchanged digit stays locked at 1.0 (42 -> 47)
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::Manual;
        cfg.digitCount = 2;
        cfg.leadingZeros = false;
        cfg.fadeUnits = FadeUnits::Frames;
        cfg.fadeDuration = 6.0;
        cfg.fadeCurve = FadeCurve::Linear;
        cfg.fadeAlignment = FadeAlignment::StartAtChange;
        cfg.manualValueTrack.keyframes = {{0.0, 42.0}, {20.0, 47.0}};

        for (int f = 20; f <= 26; ++f) {
            auto w = DigitAnimator::evaluateWeights(cfg, static_cast<double>(f), 24.0);
            CHECK_NEAR(w.weights[0][4], 1.0f, 1e-5f);
        }
    }

    // 4. Seconds fade duration (0.25s @ 24fps == 6 frames, FinishAtChange -> midpoint at frame 57)
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::Manual;
        cfg.digitCount = 1;
        cfg.fadeUnits = FadeUnits::Seconds;
        cfg.fadeDuration = 0.25;
        cfg.fadeCurve = FadeCurve::Linear;
        cfg.fadeAlignment = FadeAlignment::FinishAtChange;
        cfg.manualValueTrack.keyframes = {{0.0, 4.0}, {60.0, 3.0}};

        auto w57 = DigitAnimator::evaluateWeights(cfg, 57.0, 24.0);
        CHECK_NEAR(w57.weights[0][4], 0.5f, 1e-4f);
        CHECK_NEAR(w57.weights[0][3], 0.5f, 1e-4f);
    }

    // 5. Physical Nixie asymmetric curve (ignition faster than decay)
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::Manual;
        cfg.digitCount = 1;
        cfg.fadeUnits = FadeUnits::Frames;
        cfg.fadeDuration = 10.0;
        cfg.fadeCurve = FadeCurve::PhysicalNixie;
        cfg.fadeAlignment = FadeAlignment::StartAtChange;
        cfg.manualValueTrack.keyframes = {{0.0, 4.0}, {10.0, 3.0}};

        // At u = 0.35 (frame 13.5), incoming digit 3 is already 1.0, outgoing digit 4 is still decaying > 0.3
        auto w = DigitAnimator::evaluateWeights(cfg, 13.5, 24.0);
        CHECK_NEAR(w.weights[0][3], 1.0f, 1e-4f);
        CHECK(w.weights[0][4] > 0.3f && w.weights[0][4] < 0.6f);
    }

    // 6. Counter mode: count up, countdown with stop clamp, pre-start hold
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::Counter;
        cfg.digitCount = 2;
        cfg.leadingZeros = true;
        cfg.counterStartValue = 0;
        cfg.counterRatePerSec = 1.0;
        cfg.counterStartFrame = 10.0;
        cfg.fadeDuration = 0.0;

        // Prior to start frame holds StartValue
        auto dPre = DigitAnimator::evaluateTargetDigits(cfg, 5.0, 24.0);
        CHECK(dPre[0] == 0 && dPre[1] == 0);

        // At frame 10 + 24 = 34 -> value 1; at frame 10 + 48 = 58 -> value 2
        auto d1 = DigitAnimator::evaluateTargetDigits(cfg, 34.0, 24.0);
        CHECK(d1[0] == 0 && d1[1] == 1);
        auto d2 = DigitAnimator::evaluateTargetDigits(cfg, 58.0, 24.0);
        CHECK(d2[0] == 0 && d2[1] == 2);

        // Countdown from 10 to 0 with clamp
        cfg.counterStartValue = 10;
        cfg.counterRatePerSec = -1.0;
        cfg.counterStartFrame = 0.0;
        cfg.counterUseStopValue = true;
        cfg.counterStopValue = 0;

        auto cd0 = DigitAnimator::evaluateTargetDigits(cfg, 0.0, 24.0);
        CHECK(cd0[0] == 1 && cd0[1] == 0);
        auto cd1 = DigitAnimator::evaluateTargetDigits(cfg, 24.0, 24.0);
        CHECK(cd1[0] == 0 && cd1[1] == 9);
        auto cdEnd = DigitAnimator::evaluateTargetDigits(cfg, 500.0, 24.0);
        CHECK(cdEnd[0] == 0 && cdEnd[1] == 0);
    }

    // 7. Fast counter overlapping decay (ticks every 2 frames, fade = 6 frames)
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::Counter;
        cfg.digitCount = 1;
        cfg.counterStartValue = 0;
        cfg.counterRatePerSec = 12.0; // 1 tick every 2 frames at 24fps
        cfg.counterStartFrame = 0.0;
        cfg.fadeUnits = FadeUnits::Frames;
        cfg.fadeDuration = 6.0;
        cfg.fadeCurve = FadeCurve::Linear;
        cfg.fadeAlignment = FadeAlignment::StartAtChange;

        // At frame 5: ticks occurred at 2 (0->1) and 4 (1->2).
        // Digit 0 has been decaying for 3 frames -> 0.5
        // Digit 1 rose for 2 frames (0 -> 1/3) then decayed for 1 frame -> 1/6
        // Digit 2 rose for 1 frame -> 1/6
        auto w5 = DigitAnimator::evaluateWeights(cfg, 5.0, 24.0);
        CHECK_NEAR(w5.weights[0][0], 0.5f, 1e-4f);
        CHECK_NEAR(w5.weights[0][1], 1.0f / 6.0f, 1e-4f);
        CHECK_NEAR(w5.weights[0][2], 1.0f / 6.0f, 1e-4f);
    }

    // 8. Per-Digit mode & decoupled Display Power cooldown (independent of Fade Duration / Fade Alignment)
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::PerDigit;
        cfg.digitCount = 4;
        cfg.perDigitTracks[0] = ParamTrack::constant(-1.0);
        cfg.perDigitTracks[1] = ParamTrack::constant(0.0);
        cfg.perDigitTracks[2] = ParamTrack::constant(7.0);
        cfg.perDigitTracks[3] = ParamTrack::constant(-1.0);
        cfg.fadeUnits = FadeUnits::Frames;
        cfg.fadeDuration = 6.0; // Distinct from cooldownDuration to verify decoupling
        cfg.fadeCurve = FadeCurve::Linear;
        cfg.fadeAlignment = FadeAlignment::FinishAtChange;
        cfg.powerTrack.keyframes = {{0.0, 1.0}, {10.0, 0.0}};
        cfg.powerFlicker.cooldownDuration = 4.0;
        cfg.powerFlicker.tubeStagger = 0.0;
        cfg.powerFlicker.steadyFlicker = 0.0;
        cfg.powerFlicker.agingGrit = 0.0;

        auto wOn = DigitAnimator::evaluateWeights(cfg, 5.0, 24.0);
        CHECK_NEAR(wOn.weights[0][0], 0.0f, 1e-5f);
        CHECK_NEAR(wOn.weights[1][0], 1.0f, 1e-5f);
        CHECK_NEAR(wOn.weights[2][7], 1.0f, 1e-5f);

        // Halfway through 4-frame exponential cooldown at frame 12 -> strictly < 0.5 and > 0.0
        auto wOffMid = DigitAnimator::evaluateWeights(cfg, 12.0, 24.0);
        CHECK(wOffMid.weights[1][0] > 0.01f && wOffMid.weights[1][0] < 0.5f);
        CHECK_NEAR(wOffMid.weights[1][0], wOffMid.weights[2][7], 1e-5f);
        CHECK_NEAR(wOffMid.weights[0][0], 0.0f, 1e-5f); // unlit blank tube stays 0.0

        // Fully off at frame 14 (independent of 6-frame Fade Duration)
        auto wOffDone = DigitAnimator::evaluateWeights(cfg, 14.0, 24.0);
        CHECK_NEAR(wOffDone.weights[1][0], 0.0f, 1e-5f);
        CHECK_NEAR(wOffDone.weights[2][7], 0.0f, 1e-5f);
    }

    // 9. Animated Counter Rate: decelerating from 2.0/s at frame 0 to 0.0/s at frame 48 (24fps)
    // Integral of linear ramp from 2 to 0 over 2 seconds = 2.0 units (holds at 2 after frame 48)
    {
        AnimationConfig cfg;
        cfg.mode = DriveMode::Counter;
        cfg.digitCount = 2;
        cfg.leadingZeros = true;
        cfg.counterStartValue = 0;
        cfg.counterStartFrame = 0.0;
        cfg.fadeDuration = 0.0;
        cfg.counterRateTrack.keyframes = {{0.0, 2.0}, {48.0, 0.0}};

        auto d0 = DigitAnimator::evaluateTargetDigits(cfg, 0.0, 24.0);
        CHECK(d0[0] == 0 && d0[1] == 0);
        auto d48 = DigitAnimator::evaluateTargetDigits(cfg, 48.0, 24.0);
        CHECK(d48[0] == 0 && d48[1] == 2);
        // Stays parked at 2 after rate reaches 0 (does NOT snap back to 0)
        auto d96 = DigitAnimator::evaluateTargetDigits(cfg, 96.0, 24.0);
        CHECK(d96[0] == 0 && d96[1] == 2);
    }

    std::cout << "test_animator PASSED\n";
    return 0;
}
