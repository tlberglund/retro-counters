#pragma once

#include "DigitAnimator.h"

#include <array>

namespace nixie {

// Stateless, scrub-safe, thread-safe power-transition and procedural flicker engine.
class PowerFlickerEngine {
public:
    // Computes the deterministic stagger offset (in frames) for `slotIndex` within `slotCount`.
    static double computeStaggerOffsetFrames(const PowerFlickerConfig& config,
                                             int slotIndex,
                                             int slotCount,
                                             double fps);

    // Evaluates the per-slot linear emission multipliers (>= 0.0; can briefly exceed 1.0 on warmup overshoot).
    static std::array<float, kMaxSlots> evaluateMultipliers(const PowerFlickerConfig& config,
                                                            const ParamTrack& powerTrack,
                                                            int slotCount,
                                                            double time,
                                                            double fps);

    // Evaluates a single slot's power envelope + sputter + steady flicker + aging grit multiplier.
    static float evaluateSlotMultiplier(const PowerFlickerConfig& config,
                                        const ParamTrack& powerTrack,
                                        int slotIndex,
                                        int slotCount,
                                        double time,
                                        double fps);

    // Multiplies all non-BlankGap slot weights in-place by their evaluated power/flicker multipliers.
    static void applyToWeights(TubeWeights& weights,
                               const PowerFlickerConfig& config,
                               const ParamTrack& powerTrack,
                               double time,
                               double fps);
};

} // namespace nixie
