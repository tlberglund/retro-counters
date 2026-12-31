#include "DigitAnimator.h"
#include "PowerFlicker.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace nixie {

namespace {

constexpr double kEps = 1e-9;
constexpr double kNixieIgnitionFraction = 0.35;
constexpr double kNixieDecayExponent = 1.8;
constexpr int kMaxSamplePoints = 512;

double clamp01(double x) {
    return std::max(0.0, std::min(1.0, x));
}

double smoothstep(double u) {
    u = clamp01(u);
    return u * u * (3.0 - 2.0 * u);
}

double invSmoothstep(double y) {
    y = clamp01(y);
    return 0.5 - std::sin(std::asin(1.0 - 2.0 * y) / 3.0);
}

double evalCurveIn(double u, FadeCurve curve) {
    u = clamp01(u);
    switch (curve) {
        case FadeCurve::Linear:
            return u;
        case FadeCurve::Smoothstep:
            return smoothstep(u);
        case FadeCurve::PhysicalNixie:
            return smoothstep(clamp01(u / kNixieIgnitionFraction));
    }
    return u;
}

double invCurveIn(double y, FadeCurve curve) {
    y = clamp01(y);
    switch (curve) {
        case FadeCurve::Linear:
            return y;
        case FadeCurve::Smoothstep:
            return invSmoothstep(y);
        case FadeCurve::PhysicalNixie:
            return kNixieIgnitionFraction * invSmoothstep(y);
    }
    return y;
}

double evalCurveOut(double u, FadeCurve curve) {
    u = clamp01(u);
    switch (curve) {
        case FadeCurve::Linear:
            return 1.0 - u;
        case FadeCurve::Smoothstep:
            return 1.0 - smoothstep(u);
        case FadeCurve::PhysicalNixie:
            return std::pow(1.0 - u, kNixieDecayExponent);
    }
    return 1.0 - u;
}

double invCurveOut(double y, FadeCurve curve) {
    y = clamp01(y);
    switch (curve) {
        case FadeCurve::Linear:
            return 1.0 - y;
        case FadeCurve::Smoothstep:
            return invSmoothstep(1.0 - y);
        case FadeCurve::PhysicalNixie:
            if (y <= 0.0) return 1.0;
            return 1.0 - std::pow(y, 1.0 / kNixieDecayExponent);
    }
    return 1.0 - y;
}

int clampDigitCount(int n) {
    return std::max(1, std::min(kMaxDigits, n));
}

bool hasAnimatedCounterRate(const AnimationConfig& config) {
    return !config.counterRateTrack.keyframes.empty() ||
           static_cast<bool>(config.counterRateTrack.evalAt);
}

int64_t evaluateCounterValue(const AnimationConfig& config, double time, double fps) {
    if (time < config.counterStartFrame - kEps || fps <= 0.0) {
        return config.counterStartValue;
    }

    if (!hasAnimatedCounterRate(config)) {
        if (std::abs(config.counterRatePerSec) < 1e-12) {
            return config.counterStartValue;
        }
        const double elapsedSec = (time - config.counterStartFrame) / fps;
        double raw = static_cast<double>(config.counterStartValue) + config.counterRatePerSec * elapsedSec;

        if (config.counterUseStopValue) {
            const double stop = static_cast<double>(config.counterStopValue);
            if (config.counterRatePerSec > 0.0) {
                raw = std::min(raw, stop);
            } else {
                raw = std::max(raw, stop);
            }
        }

        if (config.counterRatePerSec > 0.0) {
            return static_cast<int64_t>(std::floor(raw + kEps));
        } else {
            return static_cast<int64_t>(std::ceil(raw - kEps));
        }
    }

    // Animated counter rate: integrate rate(tau) / fps from startFrame to time via trapezoidal rule
    const double span = time - config.counterStartFrame;
    if (span <= kEps) {
        return config.counterStartValue;
    }

    // Use 1-frame steps (capped at 4096 steps for very long clips)
    const int steps = std::max(1, std::min(4096, static_cast<int>(std::ceil(span))));
    const double dt = span / static_cast<double>(steps);
    const double dtSec = dt / fps;

    double accum = static_cast<double>(config.counterStartValue);
    double rPrev = config.counterRateTrack.sample(config.counterStartFrame, false);
    const double stop = static_cast<double>(config.counterStopValue);

    for (int s = 1; s <= steps; ++s) {
        const double ts = config.counterStartFrame + static_cast<double>(s) * dt;
        const double rCur = config.counterRateTrack.sample(ts, false);
        const double delta = 0.5 * (rPrev + rCur) * dtSec;
        accum += delta;
        if (config.counterUseStopValue) {
            if (delta > 0.0 && accum > stop) accum = stop;
            else if (delta < 0.0 && accum < stop) accum = stop;
        }
        rPrev = rCur;
    }

    if (rPrev < -1e-9) {
        return static_cast<int64_t>(std::ceil(accum - kEps));
    }
    return static_cast<int64_t>(std::floor(accum + kEps));
}

void collectTrackKeyframesInWindow(const ParamTrack& track,
                                   double tStart,
                                   double tEnd,
                                   std::vector<double>& times) {
    collectKeyframesInWindow(track, tStart, tEnd, times);
}

void collectCandidateTimes(const AnimationConfig& config,
                           double tStart,
                           double tEnd,
                           double fps,
                           std::vector<double>& times) {
    times.clear();
    times.push_back(tStart);
    times.push_back(tEnd);

    const int nDigits = clampDigitCount(config.digitCount);
    bool needsSampling = false;

    if (config.mode == DriveMode::Manual) {
        collectTrackKeyframesInWindow(config.manualValueTrack, tStart, tEnd, times);
        if (!config.stepAtKeyframes || config.manualValueTrack.keyframes.empty()) {
            if (config.manualValueTrack.evalAt) {
                needsSampling = true;
            }
        }
    } else if (config.mode == DriveMode::PerDigit) {
        for (int i = 0; i < nDigits; ++i) {
            collectTrackKeyframesInWindow(config.perDigitTracks[i], tStart, tEnd, times);
            if (!config.stepAtKeyframes || config.perDigitTracks[i].keyframes.empty()) {
                if (config.perDigitTracks[i].evalAt) {
                    needsSampling = true;
                }
            }
        }
    } else if (config.mode == DriveMode::Counter) {
        if (hasAnimatedCounterRate(config)) {
            collectTrackKeyframesInWindow(config.counterRateTrack, tStart, tEnd, times);
            needsSampling = true;
        } else if (fps > 0.0 && std::abs(config.counterRatePerSec) >= 1e-12) {
            const double framesPerTick = fps / std::abs(config.counterRatePerSec);
            if (tEnd >= config.counterStartFrame) {
                const double winStart = std::max(tStart, config.counterStartFrame);
                const double kFirstD = std::floor((winStart - config.counterStartFrame) / framesPerTick) + 1.0;
                const double kLastD = std::floor((tEnd - config.counterStartFrame + kEps) / framesPerTick);
                const double tickCount = kLastD - kFirstD + 1.0;
                if (tickCount > 0.0 && tickCount <= kMaxSamplePoints) {
                    for (int64_t k = static_cast<int64_t>(std::max(1.0, kFirstD));
                         k <= static_cast<int64_t>(kLastD); ++k) {
                        const double tk = config.counterStartFrame + static_cast<double>(k) * framesPerTick;
                        if (tk > tStart + kEps && tk <= tEnd + kEps) {
                            times.push_back(std::min(tk, tEnd));
                        }
                    }
                } else if (tickCount > kMaxSamplePoints) {
                    needsSampling = true;
                }
            }
        }
    }

    if (needsSampling) {
        appendSamplingGrid(tStart, tEnd, times);
    }

    sortAndDedupeTimes(times);
}

} // namespace

void computeFadeWindow(const FadeSettings& fade,
                       double time,
                       double fps,
                       double& fadeFramesOut,
                       double& tStartOut,
                       double& evalTimeOut) {
    const double effectiveFps = (fps > 0.0) ? fps : 24.0;
    fadeFramesOut = (fade.units == FadeUnits::Frames)
                        ? std::max(0.0, fade.duration)
                        : std::max(0.0, fade.duration * effectiveFps);
    evalTimeOut = time;
    switch (fade.alignment) {
        case FadeAlignment::FinishAtChange:
            evalTimeOut = time + fadeFramesOut;
            break;
        case FadeAlignment::Centered:
            evalTimeOut = time + 0.5 * fadeFramesOut;
            break;
        case FadeAlignment::StartAtChange:
            evalTimeOut = time;
            break;
    }
    tStartOut = evalTimeOut - fadeFramesOut;
}

void collectKeyframesInWindow(const ParamTrack& track,
                              double tStart,
                              double tEnd,
                              std::vector<double>& times) {
    for (const auto& kf : track.keyframes) {
        if (kf.time > tStart + kEps && kf.time <= tEnd + kEps) {
            times.push_back(std::min(kf.time, tEnd));
        }
    }
}

void appendSamplingGrid(double tStart, double tEnd, std::vector<double>& times) {
    const double span = tEnd - tStart;
    if (span <= kEps) return;
    const int steps = std::min(kMaxSamplePoints, std::max(16, static_cast<int>(std::ceil(span * 2.0))));
    for (int s = 1; s < steps; ++s) {
        times.push_back(tStart + span * (static_cast<double>(s) / static_cast<double>(steps)));
    }
    const int firstInt = static_cast<int>(std::floor(tStart)) + 1;
    const int lastInt = static_cast<int>(std::floor(tEnd));
    if (lastInt - firstInt <= kMaxSamplePoints) {
        for (int f = firstInt; f <= lastInt; ++f) {
            const double tf = static_cast<double>(f);
            if (tf > tStart + kEps && tf < tEnd - kEps) {
                times.push_back(tf);
            }
        }
    }
}

void sortAndDedupeTimes(std::vector<double>& times) {
    std::sort(times.begin(), times.end());
    std::vector<double> dedup;
    dedup.reserve(times.size());
    for (double t : times) {
        if (dedup.empty() || t - dedup.back() > 1e-6) {
            dedup.push_back(t);
        }
    }
    times.swap(dedup);
}

TubeWeights solveSlotCrossFade(int slotCount,
                               const std::array<SlotKind, kMaxSlots>& slotKinds,
                               const FadeSettings& fade,
                               double time,
                               double fps,
                               const std::vector<double>& candidateTimes,
                               bool refineContinuousTransitions,
                               const std::function<std::array<int, kMaxSlots>(double)>& evalTargets) {
    TubeWeights out;
    const int n = std::max(1, std::min(kMaxSlots, slotCount));
    out.activeDigitCount = n;
    out.slotKinds = slotKinds;

    double fadeFrames = 0.0;
    double tStart = time;
    double evalTime = time;
    computeFadeWindow(fade, time, fps, fadeFrames, tStart, evalTime);

    if (fadeFrames <= 1e-6 || candidateTimes.empty()) {
        const auto target = evalTargets(time);
        for (int i = 0; i < n; ++i) {
            if (target[i] >= 0 && target[i] < kNumDigits) {
                out.weights[i][target[i]] = 1.0f;
            }
        }
        return out;
    }

    std::vector<std::array<int, kMaxSlots>> samples(candidateTimes.size());
    for (size_t k = 0; k < candidateTimes.size(); ++k) {
        samples[k] = evalTargets(candidateTimes[k]);
    }

    for (int i = 0; i < n; ++i) {
        if (slotKinds[i] == SlotKind::BlankGap) {
            continue;
        }
        struct Event {
            double t;
            int toDigit;
        };

        const int initialDigit = samples[0][i];
        int currentDigit = initialDigit;
        std::vector<Event> events;

        for (size_t k = 1; k < candidateTimes.size(); ++k) {
            const int d = samples[k][i];
            if (d != currentDigit) {
                double eventTime = candidateTimes[k];
                const double tPrev = candidateTimes[k - 1];
                if (refineContinuousTransitions && eventTime - tPrev > 1e-4) {
                    double lo = tPrev;
                    double hi = eventTime;
                    for (int iter = 0; iter < 8; ++iter) {
                        const double mid = 0.5 * (lo + hi);
                        const int dm = evalTargets(mid)[i];
                        if (dm == currentDigit) {
                            lo = mid;
                        } else {
                            hi = mid;
                        }
                    }
                    eventTime = hi;
                }
                events.push_back({eventTime, d});
                currentDigit = d;
            }
        }

        if (events.empty()) {
            if (initialDigit >= 0 && initialDigit < kNumDigits) {
                out.weights[i][initialDigit] = 1.0f;
            }
            continue;
        }

        std::array<double, kNumDigits> state{};
        if (initialDigit >= 0 && initialDigit < kNumDigits) {
            state[initialDigit] = 1.0;
        }

        int activeDigit = initialDigit;
        double segStart = tStart;

        auto advanceSegment = [&](double segEnd) {
            const double dt = segEnd - segStart;
            if (dt <= 0.0) {
                segStart = segEnd;
                return;
            }
            const double du = dt / fadeFrames;
            for (int d = 0; d < kNumDigits; ++d) {
                if (d == activeDigit) {
                    if (state[d] < 1.0) {
                        const double u0 = invCurveIn(state[d], fade.curve);
                        state[d] = evalCurveIn(u0 + du, fade.curve);
                    }
                } else {
                    if (state[d] > 0.0) {
                        const double u0 = invCurveOut(state[d], fade.curve);
                        state[d] = evalCurveOut(u0 + du, fade.curve);
                    }
                }
            }
            segStart = segEnd;
        };

        for (const auto& ev : events) {
            advanceSegment(ev.t);
            activeDigit = ev.toDigit;
        }
        advanceSegment(evalTime);

        for (int d = 0; d < kNumDigits; ++d) {
            out.weights[i][d] = static_cast<float>(clamp01(state[d]));
        }
    }

    return out;
}

double ParamTrack::sample(double time, bool stepAtKeyframes) const {
    if (stepAtKeyframes && !keyframes.empty()) {
        if (time < keyframes.front().time - kEps) {
            return keyframes.front().value;
        }
        // Binary search for latest keyframe with kf.time <= time + kEps
        auto it = std::upper_bound(
            keyframes.begin(), keyframes.end(), time + kEps,
            [](double t, const Keyframe& kf) { return t < kf.time; });
        if (it == keyframes.begin()) {
            return keyframes.front().value;
        }
        --it;
        return it->value;
    }
    if (evalAt) {
        return evalAt(time);
    }
    if (!keyframes.empty()) {
        // Linear interpolation fallback if evalAt not provided
        if (time <= keyframes.front().time) return keyframes.front().value;
        if (time >= keyframes.back().time) return keyframes.back().value;
        auto it = std::upper_bound(
            keyframes.begin(), keyframes.end(), time,
            [](double t, const Keyframe& kf) { return t < kf.time; });
        const auto& k1 = *it;
        const auto& k0 = *(it - 1);
        const double denom = k1.time - k0.time;
        if (denom <= kEps) return k1.value;
        const double u = (time - k0.time) / denom;
        return k0.value + u * (k1.value - k0.value);
    }
    return constantValue;
}

std::array<int, kMaxDigits> DigitAnimator::formatIntegerDigits(int64_t value,
                                                               int digitCount,
                                                               bool leadingZeros) {
    std::array<int, kMaxDigits> result;
    result.fill(-1);

    const int n = clampDigitCount(digitCount);
    uint64_t mag = (value < 0)
                       ? static_cast<uint64_t>(-(value + 1)) + 1ULL
                       : static_cast<uint64_t>(value);

    // Fill least-significant digit on the right (index n - 1) down to 0
    for (int i = n - 1; i >= 0; --i) {
        result[i] = static_cast<int>(mag % 10ULL);
        mag /= 10ULL;
    }

    if (!leadingZeros) {
        // Blank leading zeros up to (but not including) the rightmost tube
        for (int i = 0; i < n - 1; ++i) {
            if (result[i] == 0) {
                result[i] = -1;
            } else {
                break;
            }
        }
    }

    return result;
}

std::array<int, kMaxDigits> DigitAnimator::evaluateTargetDigits(const AnimationConfig& config,
                                                                double time,
                                                                double fps) {
    std::array<int, kMaxDigits> digits;
    digits.fill(-1);

    const int n = clampDigitCount(config.digitCount);

    switch (config.mode) {
        case DriveMode::Manual: {
            const double val = config.manualValueTrack.sample(time, config.stepAtKeyframes);
            const int64_t ival = static_cast<int64_t>(std::llround(val));
            return formatIntegerDigits(ival, n, config.leadingZeros);
        }
        case DriveMode::Counter: {
            const int64_t ival = evaluateCounterValue(config, time, fps);
            return formatIntegerDigits(ival, n, config.leadingZeros);
        }
        case DriveMode::PerDigit: {
            for (int i = 0; i < n; ++i) {
                const int d = static_cast<int>(
                    std::llround(config.perDigitTracks[i].sample(time, config.stepAtKeyframes)));
                if (d >= 0 && d <= 9) {
                    digits[i] = d;
                } else {
                    digits[i] = -1;
                }
            }
            return digits;
        }
    }

    return digits;
}

TubeWeights DigitAnimator::evaluateWeights(const AnimationConfig& config,
                                           double time,
                                           double fps) {
    const int n = clampDigitCount(config.digitCount);
    std::array<SlotKind, kMaxSlots> kinds;
    kinds.fill(SlotKind::DigitTube);

    const double effectiveFps = (fps > 0.0) ? fps : 24.0;
    FadeSettings fade{config.fadeUnits, config.fadeDuration, config.fadeCurve, config.fadeAlignment};

    double fadeFrames = 0.0;
    double tStart = time;
    double evalTime = time;
    computeFadeWindow(fade, time, effectiveFps, fadeFrames, tStart, evalTime);

    std::vector<double> times;
    if (fadeFrames > 1e-6) {
        collectCandidateTimes(config, tStart, evalTime, effectiveFps, times);
    }

    const bool refine = (config.mode != DriveMode::Counter) && (!config.stepAtKeyframes);
    TubeWeights out = solveSlotCrossFade(
        n, kinds, fade, time, effectiveFps, times, refine,
        [&](double t) {
            std::array<int, kMaxSlots> res;
            res.fill(-1);
            const auto d = evaluateTargetDigits(config, t, effectiveFps);
            for (int i = 0; i < n; ++i) res[i] = d[i];
            return res;
        });

    PowerFlickerConfig pf = config.powerFlicker;
    pf.durationUnits = config.fadeUnits;
    PowerFlickerEngine::applyToWeights(out, pf, config.powerTrack, time, effectiveFps);
    return out;
}

} // namespace nixie
