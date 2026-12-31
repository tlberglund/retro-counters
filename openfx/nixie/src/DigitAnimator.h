#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace nixie {

static constexpr int kMaxDigits = 12;
static constexpr int kMaxSlots  = 16;
static constexpr int kNumDigits = 10;

enum class SlotKind : int {
    DigitTube   = 0, // digitLayers[0] (base_off) + sum(w[0..9] * digitLayers[1..10])
    ColonBulb   = 1, // sepLayers[0] (colon_off) + w[0] * sepLayers[1] (colon_delta)
    DecimalBulb = 2, // sepLayers[2] (decimal_off) + w[0] * sepLayers[3] (decimal_delta)
    BlankGap    = 3, // Empty horizontal spacer (no rendered pixels)
};

enum class DriveMode : int {
    Manual = 0,
    Counter = 1,
    PerDigit = 2,
};

enum class FadeUnits : int {
    Frames = 0,
    Seconds = 1,
};

enum class FadeCurve : int {
    Linear = 0,
    Smoothstep = 1,
    PhysicalNixie = 2,
};

enum class FadeAlignment : int {
    FinishAtChange = 0, // Cross-fade runs over [t_e - D, t_e] and arrives cleanly on the keyframe/beat
    Centered = 1,       // Cross-fade runs over [t_e - D/2, t_e + D/2]
    StartAtChange = 2,  // Cross-fade runs over [t_e, t_e + D]
};

enum class StaggerOrder : int {
    RandomBreakdown = 0,
    LeftToRight     = 1,
    RightToLeft     = 2,
};

struct PowerFlickerConfig {
    FadeUnits durationUnits   = FadeUnits::Frames;
    double warmupDuration     = 12.0; // In durationUnits (0 = instant on)
    double cooldownDuration   = 18.0; // In durationUnits (0 = instant off)
    double tubeStagger        = 4.0;  // Span across slots in durationUnits (0 = unison)
    StaggerOrder staggerOrder = StaggerOrder::RandomBreakdown;
    double ignitionSputter    = 0.35; // [0..1], warmup only (includes subtle ionization overshoot)
    double steadyFlicker      = 0.0;  // [0..1], continuous band-limited plasma shimmer
    double flickerSpeed       = 1.0;  // [0.1..5.0]
    double agingGrit          = 0.0;  // [0..1], sparse brief voltage micro-dips
    int flickerSeed           = 1;    // Deterministic seed for random stagger & flicker
};

struct Keyframe {
    double time = 0.0;
    double value = 0.0;
};

// Host-agnostic representation of an animatable scalar parameter.
struct ParamTrack {
    double constantValue = 0.0;
    std::function<double(double)> evalAt; // Optional continuous/host evaluator
    std::vector<Keyframe> keyframes;      // Sorted ascending by time when host exposes keyframes

    static ParamTrack constant(double v) {
        ParamTrack t;
        t.constantValue = v;
        return t;
    }

    double sample(double time, bool stepAtKeyframes) const;
};

struct AnimationConfig {
    DriveMode mode = DriveMode::Manual;
    int digitCount = 4;
    bool leadingZeros = true;
    bool stepAtKeyframes = true;

    // Fade settings
    FadeUnits fadeUnits = FadeUnits::Frames;
    double fadeDuration = 6.0;
    FadeCurve fadeCurve = FadeCurve::PhysicalNixie;
    FadeAlignment fadeAlignment = FadeAlignment::FinishAtChange;

    // Display power track (> 0.5 means powered on) and dedicated warmup/cooldown/flicker config
    ParamTrack powerTrack = ParamTrack::constant(1.0);
    PowerFlickerConfig powerFlicker;

    // Manual mode track
    ParamTrack manualValueTrack = ParamTrack::constant(0.0);

    // Counter mode parameters
    int64_t counterStartValue = 0;
    double counterRatePerSec = 1.0;
    ParamTrack counterRateTrack; // Optional animated rate track; when evalAt/keyframes present, integrates rate over time
    double counterStartFrame = 0.0;
    bool counterUseStopValue = false;
    int64_t counterStopValue = 0;

    // Per-Digit mode tracks: value < 0 means Off (-1), 0..9 means digit 0..9
    std::array<ParamTrack, kMaxDigits> perDigitTracks;

    AnimationConfig() {
        for (auto& tr : perDigitTracks) {
            tr = ParamTrack::constant(-1.0);
        }
    }
};

struct FadeSettings {
    FadeUnits units = FadeUnits::Frames;
    double duration = 6.0;
    FadeCurve curve = FadeCurve::PhysicalNixie;
    FadeAlignment alignment = FadeAlignment::FinishAtChange;
};

struct TubeWeights {
    int activeDigitCount = 4; // Total active slot count (1..kMaxSlots)
    std::array<SlotKind, kMaxSlots> slotKinds{};
    // weights[slotIndex][digit 0..9] in [0.0, 1.0]; for ColonBulb/DecimalBulb, weights[slot][0] is emission weight.
    std::array<std::array<float, kNumDigits>, kMaxSlots> weights{};

    TubeWeights() {
        slotKinds.fill(SlotKind::DigitTube);
    }
};

// Shared stateless cross-fade helpers used by Counter, Clock, and Date animators.
void computeFadeWindow(const FadeSettings& fade,
                       double time,
                       double fps,
                       double& fadeFramesOut,
                       double& tStartOut,
                       double& evalTimeOut);

void collectKeyframesInWindow(const ParamTrack& track,
                              double tStart,
                              double tEnd,
                              std::vector<double>& times);

void appendSamplingGrid(double tStart, double tEnd, std::vector<double>& times);

void sortAndDedupeTimes(std::vector<double>& times);

TubeWeights solveSlotCrossFade(int slotCount,
                               const std::array<SlotKind, kMaxSlots>& slotKinds,
                               const FadeSettings& fade,
                               double time,
                               double fps,
                               const std::vector<double>& candidateTimes,
                               bool refineContinuousTransitions,
                               const std::function<std::array<int, kMaxSlots>(double)>& evalTargets);

// Stateless, scrub-safe digit evaluator and cross-fade calculator.
class DigitAnimator {
public:
    // Converts a non-negative integer value into per-tube target digits (-1 = Off, 0..9 = digit).
    static std::array<int, kMaxDigits> formatIntegerDigits(int64_t value,
                                                           int digitCount,
                                                           bool leadingZeros);

    // Evaluates the instantaneous target digits (-1 = Off, 0..9) at `time` without fading.
    static std::array<int, kMaxDigits> evaluateTargetDigits(const AnimationConfig& config,
                                                            double time,
                                                            double fps);

    // Evaluates the cross-faded per-digit weights for all tubes at `time`.
    static TubeWeights evaluateWeights(const AnimationConfig& config,
                                       double time,
                                       double fps);
};

} // namespace nixie
