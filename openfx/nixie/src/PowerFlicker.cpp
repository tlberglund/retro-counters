#include "PowerFlicker.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nixie {

namespace {

constexpr double kTwoPi = 6.28318530717958647692;
constexpr double kPi = 3.14159265358979323846;
constexpr double kWarmupDelay = 0.08;
constexpr double kCooldownDecayK = 4.5;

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

// Pure integer hash returning deterministic value in [0.0, 1.0].
uint32_t hash3u(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B9u ^ b * 0x85EBCA6Bu ^ c * 0xC2B2AE35u;
    h ^= h >> 16u;
    h *= 0x7FEB352Du;
    h ^= h >> 15u;
    h *= 0x846CA68Bu;
    h ^= h >> 16u;
    return h;
}

double hash01(int seed, int slotIndex, uint32_t salt) {
    const uint32_t h = hash3u(static_cast<uint32_t>(seed),
                              static_cast<uint32_t>(slotIndex) + 1u,
                              salt);
    return static_cast<double>(h) / 4294967295.0;
}

// Smooth 1D cubic value noise in [0.0, 1.0].
double valueNoise1D(double x, int seed, int slotIndex, uint32_t salt) {
    const double fx = std::floor(x);
    const int64_t ix = static_cast<int64_t>(fx);
    const double t = x - fx;
    const double u = t * t * (3.0 - 2.0 * t);
    const double v0 = hash01(seed, slotIndex, static_cast<uint32_t>(ix) ^ salt);
    const double v1 = hash01(seed, slotIndex, static_cast<uint32_t>(ix + 1) ^ salt);
    return v0 + (v1 - v0) * u;
}

double toFrames(double duration, FadeUnits units, double fps) {
    const double effFps = (fps > 0.0) ? fps : 24.0;
    const double d = std::max(0.0, duration);
    return (units == FadeUnits::Seconds) ? (d * effFps) : d;
}

// Strictly monotonic cold-cathode warmup base curve [0..1] -> [0..1].
double evalWarmupBase(double u) {
    u = clamp01(u);
    if (u <= kWarmupDelay) return 0.0;
    return smoothstep((u - kWarmupDelay) / (1.0 - kWarmupDelay));
}

double invWarmupBase(double y) {
    y = clamp01(y);
    if (y <= 0.0) return 0.0;
    if (y >= 1.0) return 1.0;
    return kWarmupDelay + (1.0 - kWarmupDelay) * invSmoothstep(y);
}

// Exponential capacitor-discharge cooldown curve [0..1] -> [1..0].
// At u = 0.5, value is ~0.095 (< 0.5) and reaches exact 0.0 at u = 1.0.
double evalCooldownBase(double u) {
    u = clamp01(u);
    if (u <= 0.0) return 1.0;
    if (u >= 1.0) return 0.0;
    const double eK = std::exp(-kCooldownDecayK);
    return (std::exp(-kCooldownDecayK * u) - eK) / (1.0 - eK);
}

double invCooldownBase(double y) {
    y = clamp01(y);
    if (y <= 0.0) return 1.0;
    if (y >= 1.0) return 0.0;
    const double eK = std::exp(-kCooldownDecayK);
    const double inner = y * (1.0 - eK) + eK;
    return clamp01(-std::log(std::max(inner, eK)) / kCooldownDecayK);
}

double evaluateProceduralFlicker(const PowerFlickerConfig& config,
                                 int slotIndex,
                                 double time,
                                 double fps) {
    const double steady = clamp01(config.steadyFlicker);
    const double grit = clamp01(config.agingGrit);
    if (steady <= 1e-6 && grit <= 1e-6) {
        return 1.0;
    }

    const double effFps = (fps > 0.0) ? fps : 24.0;
    const double tSec = time / effFps;
    const double speed = std::max(0.1, std::min(5.0, config.flickerSpeed));
    const int seed = config.flickerSeed;

    double steadyMult = 1.0;
    if (steady > 1e-6) {
        const double ph1 = kTwoPi * hash01(seed, slotIndex, 0x10101u);
        const double ph2 = kTwoPi * hash01(seed, slotIndex, 0x20202u);
        const double nSlow = valueNoise1D(tSec * 4.3 * speed, seed, slotIndex, 0x30303u) * 2.0 - 1.0;
        const double nFast = valueNoise1D(tSec * 11.7 * speed, seed, slotIndex, 0x40404u) * 2.0 - 1.0;
        const double hum = 0.55 * std::sin(kTwoPi * 5.73 * speed * tSec + ph1) +
                           0.45 * std::sin(kTwoPi * 8.91 * speed * tSec + ph2);
        const double mod = 0.45 * nSlow + 0.30 * nFast + 0.25 * hum;
        steadyMult = std::max(0.05, 1.0 + 0.28 * steady * mod);
    }

    double gritMult = 1.0;
    if (grit > 1e-6) {
        const double cellDur = 0.55 / speed;
        const double cellShift = hash01(seed, slotIndex, 0x50505u);
        const double cellPos = (tSec / cellDur) + cellShift;
        const int64_t cellIdx = static_cast<int64_t>(std::floor(cellPos));
        const double cellFrac = cellPos - static_cast<double>(cellIdx);

        const uint32_t cellSalt = static_cast<uint32_t>(cellIdx);
        const double roll = hash01(seed, slotIndex, cellSalt ^ 0x9E3779B9u);
        const double prob = 0.12 + 0.48 * grit;
        if (roll < prob) {
            const double dipCenter = 0.15 + 0.70 * hash01(seed, slotIndex, cellSalt ^ 0x7F4A7C15u);
            const double dipHalfW = 0.08 + 0.06 * hash01(seed, slotIndex, cellSalt ^ 0x517CC1B7u);
            const double dist = std::abs(cellFrac - dipCenter) / dipHalfW;
            if (dist < 1.0) {
                const double pulse = 0.5 * (1.0 + std::cos(kPi * dist));
                gritMult = std::max(0.05, 1.0 - (0.65 * grit) * pulse);
            }
        }
    }

    return std::max(0.05, steadyMult * gritMult);
}

} // namespace

double PowerFlickerEngine::computeStaggerOffsetFrames(const PowerFlickerConfig& config,
                                                      int slotIndex,
                                                      int slotCount,
                                                      double fps) {
    const double staggerFrames = toFrames(config.tubeStagger, config.durationUnits, fps);
    if (staggerFrames <= 1e-6 || slotCount <= 1) {
        return 0.0;
    }

    const int clampedIdx = std::max(0, std::min(slotCount - 1, slotIndex));
    switch (config.staggerOrder) {
        case StaggerOrder::LeftToRight:
            return staggerFrames * (static_cast<double>(clampedIdx) / static_cast<double>(slotCount - 1));
        case StaggerOrder::RightToLeft:
            return staggerFrames * (static_cast<double>(slotCount - 1 - clampedIdx) / static_cast<double>(slotCount - 1));
        case StaggerOrder::RandomBreakdown:
            return staggerFrames * hash01(config.flickerSeed, clampedIdx, 0xA1B2C3D4u);
    }
    return 0.0;
}

float PowerFlickerEngine::evaluateSlotMultiplier(const PowerFlickerConfig& config,
                                                 const ParamTrack& powerTrack,
                                                 int slotIndex,
                                                 int slotCount,
                                                 double time,
                                                 double fps) {
    const double effFps = (fps > 0.0) ? fps : 24.0;
    const double warmupFrames = toFrames(config.warmupDuration, config.durationUnits, effFps);
    const double cooldownFrames = toFrames(config.cooldownDuration, config.durationUnits, effFps);
    const double staggerOffset = computeStaggerOffsetFrames(config, slotIndex, slotCount, effFps);

    const double tEff = time - staggerOffset;
    const double maxDur = std::max(warmupFrames, cooldownFrames);

    double level = 0.0;
    bool inWarmup = false;
    double warmupU = 0.0;

    if (maxDur <= 1e-6) {
        const bool isOn = powerTrack.sample(tEff, true) > 0.5;
        level = isOn ? 1.0 : 0.0;
    } else {
        const double tStart = tEff - (warmupFrames + cooldownFrames + 2.0);

        std::vector<double> times;
        times.push_back(tStart);
        times.push_back(tEff);
        collectKeyframesInWindow(powerTrack, tStart, tEff, times);

        const bool hasContinuousOnly = powerTrack.keyframes.empty() && static_cast<bool>(powerTrack.evalAt);
        if (hasContinuousOnly) {
            appendSamplingGrid(tStart, tEff, times);
        }
        sortAndDedupeTimes(times);

        auto evalPower = [&](double t) -> bool {
            return powerTrack.sample(t, true) > 0.5;
        };

        bool curOn = evalPower(times.front());
        level = curOn ? 1.0 : 0.0;
        warmupU = curOn ? 1.0 : 0.0;
        inWarmup = false;

        struct FlipEvent {
            double t;
            bool toOn;
        };
        std::vector<FlipEvent> events;

        for (size_t k = 1; k < times.size(); ++k) {
            const bool nextOn = evalPower(times[k]);
            if (nextOn != curOn) {
                double evTime = times[k];
                const double tPrev = times[k - 1];
                if (hasContinuousOnly && evTime - tPrev > 1e-4) {
                    double lo = tPrev;
                    double hi = evTime;
                    for (int iter = 0; iter < 8; ++iter) {
                        const double mid = 0.5 * (lo + hi);
                        if (evalPower(mid) == curOn) {
                            lo = mid;
                        } else {
                            hi = mid;
                        }
                    }
                    evTime = hi;
                }
                events.push_back({evTime, nextOn});
                curOn = nextOn;
            }
        }

        // Propagate scalar power envelope across segments starting from initial state
        curOn = evalPower(times.front());
        double segStart = tStart;

        auto advanceSegment = [&](double segEnd) {
            const double dt = segEnd - segStart;
            if (dt <= 0.0) {
                segStart = segEnd;
                return;
            }
            if (curOn) {
                if (warmupFrames <= 1e-6) {
                    level = 1.0;
                    warmupU = 1.0;
                    inWarmup = false;
                } else if (level < 1.0) {
                    const double u0 = invWarmupBase(level);
                    const double u1 = std::min(1.0, u0 + dt / warmupFrames);
                    level = evalWarmupBase(u1);
                    warmupU = u1;
                    inWarmup = (u1 < 1.0 - 1e-6);
                } else {
                    level = 1.0;
                    warmupU = 1.0;
                    inWarmup = false;
                }
            } else {
                inWarmup = false;
                if (cooldownFrames <= 1e-6) {
                    level = 0.0;
                } else if (level > 0.0) {
                    const double u0 = invCooldownBase(level);
                    const double u1 = std::min(1.0, u0 + dt / cooldownFrames);
                    level = evalCooldownBase(u1);
                }
            }
            segStart = segEnd;
        };

        for (const auto& ev : events) {
            advanceSegment(ev.t);
            curOn = ev.toOn;
            // Handle zero-duration instantaneous flip at exact transition timestamp
            if (curOn && warmupFrames <= 1e-6) {
                level = 1.0;
                warmupU = 1.0;
                inWarmup = false;
            } else if (!curOn && cooldownFrames <= 1e-6) {
                level = 0.0;
                inWarmup = false;
            }
        }
        advanceSegment(tEff);
    }

    // Apply warmup-only cold-cathode ignition sputter & subtle ionization overshoot
    double envelope = level;
    const double sput = clamp01(config.ignitionSputter);
    if (inWarmup && sput > 1e-6 && warmupU > 0.0 && warmupU < 1.0) {
        // Early-to-mid cold-cathode strike dips (confined strictly inside warmup window)
        const double dipEnv = std::sin(kPi * clamp01((warmupU - 0.06) / 0.66));
        const double phase = hash01(config.flickerSeed, slotIndex, 0x33445566u);
        const double osc = 0.5 - 0.5 * std::cos(kTwoPi * (3.5 * warmupU + phase));
        const double strikeDip = 1.0 - 0.82 * sput * dipEnv * dipEnv * osc;

        // Brief ionization overshoot peaking around u ~ 0.78 and tapering smoothly to 0 by u = 1.0
        const double z = (warmupU - 0.78) / 0.11;
        const double bump = std::exp(-z * z);
        const double overWin = smoothstep((warmupU - 0.55) / 0.17) * smoothstep((1.0 - warmupU) / 0.12);
        const double overshoot = 0.18 * sput * bump * overWin;

        envelope = std::max(0.0, level * strikeDip + overshoot);
    }

    if (envelope <= 1e-7) {
        return 0.0f;
    }

    const double flicker = evaluateProceduralFlicker(config, slotIndex, time, effFps);
    return static_cast<float>(std::max(0.0, envelope * flicker));
}

std::array<float, kMaxSlots> PowerFlickerEngine::evaluateMultipliers(const PowerFlickerConfig& config,
                                                                     const ParamTrack& powerTrack,
                                                                     int slotCount,
                                                                     double time,
                                                                     double fps) {
    std::array<float, kMaxSlots> out{};
    const int n = std::max(0, std::min(kMaxSlots, slotCount));
    for (int i = 0; i < n; ++i) {
        out[i] = evaluateSlotMultiplier(config, powerTrack, i, n, time, fps);
    }
    return out;
}

void PowerFlickerEngine::applyToWeights(TubeWeights& weights,
                                        const PowerFlickerConfig& config,
                                        const ParamTrack& powerTrack,
                                        double time,
                                        double fps) {
    const int n = std::max(0, std::min(kMaxSlots, weights.activeDigitCount));
    const auto mults = evaluateMultipliers(config, powerTrack, n, time, fps);
    for (int i = 0; i < n; ++i) {
        if (weights.slotKinds[i] == SlotKind::BlankGap) {
            continue;
        }
        const float m = mults[i];
        if (m <= 0.0f) {
            weights.weights[i].fill(0.0f);
        } else if (m != 1.0f) {
            for (int d = 0; d < kNumDigits; ++d) {
                weights.weights[i][d] *= m;
            }
        }
    }
}

} // namespace nixie
