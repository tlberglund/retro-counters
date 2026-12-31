#include "TimeDateAnimator.h"
#include "PowerFlicker.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace nixie {

namespace {

constexpr double kEps = 1e-9;
constexpr double kQuantEps = 1e-7;
constexpr double kSlopeProbe = 1e-3;
constexpr double kTwoPi = 6.28318530717958647692;
constexpr int kMaxClockTickCandidates = 512;

int clampFracDigits(int f) {
    return std::max(0, std::min(3, f));
}

bool isTrackAnimated(const ParamTrack& track) {
    return !track.keyframes.empty() || static_cast<bool>(track.evalAt);
}

double integrateRateTrack(const ParamTrack& track,
                          double startFrame,
                          double time,
                          double fps) {
    if (time <= startFrame + kEps || fps <= 0.0) {
        return 0.0;
    }
    if (!isTrackAnimated(track)) {
        if (std::abs(track.constantValue) < 1e-12) {
            return 0.0;
        }
        return track.constantValue * ((time - startFrame) / fps);
    }

    const double span = time - startFrame;
    const int steps = std::max(1, std::min(4096, static_cast<int>(std::ceil(span))));
    const double dt = span / static_cast<double>(steps);
    const double dtSec = dt / fps;

    double accum = 0.0;
    double rPrev = track.sample(startFrame, false);
    for (int s = 1; s <= steps; ++s) {
        const double ts = startFrame + static_cast<double>(s) * dt;
        const double rCur = track.sample(ts, false);
        accum += 0.5 * (rPrev + rCur) * dtSec;
        rPrev = rCur;
    }
    return accum;
}

int64_t floorDiv(int64_t a, int64_t b) {
    int64_t q = a / b;
    int64_t r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) {
        --q;
    }
    return q;
}

int64_t floorMod(int64_t a, int64_t b) {
    int64_t r = a % b;
    if (r < 0) r += b;
    return r;
}

int64_t quantizeDirected(double val, double slope) {
    if (slope < -1e-9) {
        return static_cast<int64_t>(std::ceil(val - kQuantEps));
    }
    return static_cast<int64_t>(std::floor(val + kQuantEps));
}

int64_t monthIndexToDay(int64_t mi) {
    const int64_t y = floorDiv(mi, 12);
    const int m = static_cast<int>(mi - y * 12) + 1; // 1..12
    return daysFromCivil(y, m, 1);
}

void writeUnitDigits(int64_t val,
                     int width,
                     bool leadingZeros,
                     std::array<int, kMaxSlots>& out,
                     int& cursor) {
    int64_t mag = std::abs(val);
    int digits[8] = {};
    for (int i = width - 1; i >= 0; --i) {
        digits[i] = static_cast<int>(mag % 10);
        mag /= 10;
    }
    if (!leadingZeros) {
        for (int i = 0; i < width - 1; ++i) {
            if (digits[i] == 0) {
                digits[i] = -1;
            } else {
                break;
            }
        }
    }
    for (int i = 0; i < width && cursor < kMaxSlots; ++i) {
        out[cursor++] = digits[i];
    }
}

double evalContinuousDateJ(const DateConfig& config, double time, double& tmOut, double& yearOut) {
    const double y = config.yearTrack.sample(time, config.stepAtKeyframes);
    const double m = config.monthTrack.sample(time, config.stepAtKeyframes);
    const double d = config.dayTrack.sample(time, config.stepAtKeyframes);

    yearOut = y;
    const double tm = y * 12.0 + (m - 1.0);
    tmOut = tm;

    const int64_t mi = static_cast<int64_t>(std::floor(tm));
    const double fm = tm - static_cast<double>(mi);
    const int64_t j0 = monthIndexToDay(mi);
    const int64_t j1 = monthIndexToDay(mi + 1);
    return static_cast<double>(j0) + fm * static_cast<double>(j1 - j0) + (d - 1.0);
}

} // namespace

// ============================================================================
// Proleptic Gregorian Calendar Math (Howard Hinnant)
// ============================================================================

int64_t daysFromCivil(int64_t year, int month, int day) {
    year -= (month <= 2) ? 1 : 0;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const uint64_t yoe = static_cast<uint64_t>(year - era * 400);
    const uint64_t mp = static_cast<uint64_t>(month + (month > 2 ? -3 : 9));
    const uint64_t doy = (153ULL * mp + 2ULL) / 5ULL + static_cast<uint64_t>(day - 1);
    const uint64_t doe = yoe * 365ULL + yoe / 4ULL - yoe / 100ULL + doy;
    return era * 146097LL + static_cast<int64_t>(doe) - 719468LL;
}

CivilDate civilFromDays(int64_t daysSinceEpoch) {
    int64_t z = daysSinceEpoch + 719468LL;
    const int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
    const uint64_t doe = static_cast<uint64_t>(z - era * 146097LL);
    const uint64_t yoe = (doe - doe / 1460ULL + doe / 36524ULL - doe / 146096ULL) / 365ULL;
    int64_t y = static_cast<int64_t>(yoe) + era * 400LL;
    const uint64_t doy = doe - (365ULL * yoe + yoe / 4ULL - yoe / 100ULL);
    const uint64_t mp = (5ULL * doy + 2ULL) / 153ULL;
    const uint64_t d = doy - (153ULL * mp + 2ULL) / 5ULL + 1ULL;
    const uint64_t m = mp + (mp < 10ULL ? 3ULL : static_cast<uint64_t>(-9LL));
    y += (m <= 2ULL) ? 1 : 0;
    return {y, static_cast<int>(m), static_cast<int>(d)};
}

// ============================================================================
// ClockAnimator
// ============================================================================

SlotLayoutSpec ClockAnimator::buildSlotSpec(const ClockConfig& config) {
    SlotLayoutSpec spec;
    const int frac = clampFracDigits(config.fractionalDigits);
    const bool showH = config.showHours;
    const bool showM = config.showMinutes;
    const bool showS = config.showSeconds || (!showH && !showM && frac == 0);

    int cursor = 0;
    bool prevUnit = false;

    if (showH) {
        spec.slotKinds[cursor++] = SlotKind::DigitTube;
        spec.slotKinds[cursor++] = SlotKind::DigitTube;
        prevUnit = true;
    }
    if (showM) {
        if (prevUnit) {
            spec.slotKinds[cursor++] = SlotKind::ColonBulb;
        }
        spec.slotKinds[cursor++] = SlotKind::DigitTube;
        spec.slotKinds[cursor++] = SlotKind::DigitTube;
        prevUnit = true;
    }
    if (showS) {
        if (prevUnit) {
            spec.slotKinds[cursor++] = SlotKind::ColonBulb;
        }
        spec.slotKinds[cursor++] = SlotKind::DigitTube;
        spec.slotKinds[cursor++] = SlotKind::DigitTube;
        prevUnit = true;
    }
    if (frac > 0) {
        spec.slotKinds[cursor++] = SlotKind::DecimalBulb;
        for (int i = 0; i < frac; ++i) {
            spec.slotKinds[cursor++] = SlotKind::DigitTube;
        }
    }

    spec.slotCount = cursor;
    return spec;
}

double ClockAnimator::evaluateTotalSeconds(const ClockConfig& config,
                                           double time,
                                           double fps) {
    const double effectiveFps = (fps > 0.0) ? fps : 24.0;
    const double h  = config.hoursTrack.sample(time, config.stepAtKeyframes);
    const double m  = config.minutesTrack.sample(time, config.stepAtKeyframes);
    const double s  = config.secondsTrack.sample(time, config.stepAtKeyframes);
    const double ms = config.millisecondsTrack.sample(time, config.stepAtKeyframes);

    double total = h * 3600.0 + m * 60.0 + s + ms * 0.001;
    total += integrateRateTrack(config.autoTickRateTrack, config.tickStartFrame, time, effectiveFps);
    return total;
}

std::array<int, kMaxSlots> ClockAnimator::evaluateTargetSlots(const ClockConfig& config,
                                                              double time,
                                                              double fps) {
    std::array<int, kMaxSlots> result;
    result.fill(-1);

    const double effectiveFps = (fps > 0.0) ? fps : 24.0;
    const int frac = clampFracDigits(config.fractionalDigits);
    const bool showH = config.showHours;
    const bool showM = config.showMinutes;
    const bool showS = config.showSeconds || (!showH && !showM && frac == 0);

    const double totalSec = evaluateTotalSeconds(config, time, effectiveFps);
    double slope = 0.0;
    if (!config.stepAtKeyframes ||
        std::abs(config.autoTickRateTrack.sample(time, false)) > 1e-12 ||
        isTrackAnimated(config.autoTickRateTrack)) {
        const double tLo = evaluateTotalSeconds(config, time - kSlopeProbe, effectiveFps);
        const double tHi = evaluateTotalSeconds(config, time + kSlopeProbe, effectiveFps);
        slope = (tHi - tLo) / (2.0 * kSlopeProbe);
    }

    int64_t ticksPerSec = 1;
    for (int i = 0; i < frac; ++i) ticksPerSec *= 10;

    int64_t totalTicks = 0;
    if (frac > 0) {
        totalTicks = quantizeDirected(totalSec * static_cast<double>(ticksPerSec), slope);
    } else if (showS) {
        totalTicks = quantizeDirected(totalSec, slope);
    } else if (showM) {
        totalTicks = quantizeDirected(totalSec / 60.0, slope) * 60LL;
    } else {
        totalTicks = quantizeDirected(totalSec / 3600.0, slope) * 3600LL;
    }

    int64_t displayHour = 0;
    int64_t displayMin  = 0;
    int64_t displaySec  = 0;
    int64_t displayFrac = 0;

    if (config.hoursMode == HoursMode::Stopwatch) {
        const int64_t clamped = std::max<int64_t>(0, totalTicks);
        displayFrac = clamped % ticksPerSec;
        const int64_t wholeSec = clamped / ticksPerSec;
        displaySec  = wholeSec % 60;
        displayMin  = (wholeSec / 60) % 60;
        displayHour = (wholeSec / 3600) % 100;
    } else {
        const int64_t dayTicks = 86400LL * ticksPerSec;
        const int64_t wrapped = floorMod(totalTicks, dayTicks);
        displayFrac = wrapped % ticksPerSec;
        const int64_t wholeSec = wrapped / ticksPerSec;
        displaySec  = wholeSec % 60;
        displayMin  = (wholeSec / 60) % 60;
        const int64_t hour24 = (wholeSec / 3600) % 24;
        if (config.hoursMode == HoursMode::Hours12) {
            const int64_t h12 = hour24 % 12;
            displayHour = (h12 == 0) ? 12 : h12;
        } else {
            displayHour = hour24;
        }
    }

    // Determine colon target state (0 = illuminated, -1 = unlit glass only)
    int colonTarget = 0;
    if (config.colonMode == ColonMode::Off) {
        colonTarget = -1;
    } else if (config.colonMode == ColonMode::Blink1Hz) {
        const double phaseSec = (time - config.tickStartFrame) / effectiveFps;
        const double fracPhase = phaseSec - std::floor(phaseSec + kEps);
        colonTarget = (fracPhase < 0.5) ? 0 : -1;
    }

    int cursor = 0;
    bool prevUnit = false;
    bool leftmostUnit = true;

    if (showH) {
        writeUnitDigits(displayHour, 2, leftmostUnit ? config.leadingZeros : true, result, cursor);
        prevUnit = true;
        leftmostUnit = false;
    }
    if (showM) {
        if (prevUnit) {
            result[cursor++] = colonTarget;
        }
        writeUnitDigits(displayMin, 2, leftmostUnit ? config.leadingZeros : true, result, cursor);
        prevUnit = true;
        leftmostUnit = false;
    }
    if (showS) {
        if (prevUnit) {
            result[cursor++] = colonTarget;
        }
        writeUnitDigits(displaySec, 2, leftmostUnit ? config.leadingZeros : true, result, cursor);
        prevUnit = true;
        leftmostUnit = false;
    }
    if (frac > 0) {
        result[cursor++] = 0; // Decimal bulb is steady on while display is powered
        writeUnitDigits(displayFrac, frac, true, result, cursor);
    }

    return result;
}

TubeWeights ClockAnimator::evaluateWeights(const ClockConfig& config,
                                           double time,
                                           double fps) {
    const double effectiveFps = (fps > 0.0) ? fps : 24.0;
    const SlotLayoutSpec spec = buildSlotSpec(config);

    double fadeFrames = 0.0;
    double tStart = time;
    double evalTime = time;
    computeFadeWindow(config.fade, time, effectiveFps, fadeFrames, tStart, evalTime);

    std::vector<double> times;
    const bool hasAutoTick = isTrackAnimated(config.autoTickRateTrack) ||
                             std::abs(config.autoTickRateTrack.constantValue) >= 1e-12;
    const bool hasAnimatedUnit = isTrackAnimated(config.hoursTrack) ||
                                 isTrackAnimated(config.minutesTrack) ||
                                 isTrackAnimated(config.secondsTrack) ||
                                 isTrackAnimated(config.millisecondsTrack);

    if (fadeFrames > 1e-6) {
        times.push_back(tStart);
        times.push_back(evalTime);

        collectKeyframesInWindow(config.hoursTrack, tStart, evalTime, times);
        collectKeyframesInWindow(config.minutesTrack, tStart, evalTime, times);
        collectKeyframesInWindow(config.secondsTrack, tStart, evalTime, times);
        collectKeyframesInWindow(config.millisecondsTrack, tStart, evalTime, times);
        collectKeyframesInWindow(config.autoTickRateTrack, tStart, evalTime, times);

        if (config.colonMode == ColonMode::Blink1Hz) {
            const double halfSecFrames = 0.5 * effectiveFps;
            const double kFirstD = std::floor((tStart - config.tickStartFrame) / halfSecFrames) + 1.0;
            const double kLastD = std::floor((evalTime - config.tickStartFrame + kEps) / halfSecFrames);
            const double blinkCount = kLastD - kFirstD + 1.0;
            if (blinkCount > 0.0 && blinkCount <= kMaxClockTickCandidates) {
                for (int64_t k = static_cast<int64_t>(kFirstD); k <= static_cast<int64_t>(kLastD); ++k) {
                    const double tk = config.tickStartFrame + static_cast<double>(k) * halfSecFrames;
                    if (tk > tStart + kEps && tk <= evalTime + kEps) {
                        times.push_back(std::min(tk, evalTime));
                    }
                }
            }
        }

        bool needsSampling = false;
        if (hasAutoTick) {
            needsSampling = true;
        }
        if (!config.stepAtKeyframes && hasAnimatedUnit) {
            needsSampling = true;
        }
        if (needsSampling) {
            appendSamplingGrid(tStart, evalTime, times);
        }
        sortAndDedupeTimes(times);
    }

    const bool refine = (!config.stepAtKeyframes && hasAnimatedUnit) || hasAutoTick;
    TubeWeights out = solveSlotCrossFade(
        spec.slotCount, spec.slotKinds, config.fade, time, effectiveFps, times, refine,
        [&](double t) { return evaluateTargetSlots(config, t, effectiveFps); });

    // For Pulse1Hz, modulate colon emission smoothly with a 1 Hz raised cosine before power/flicker scaling.
    if (config.colonMode == ColonMode::Pulse1Hz) {
        const double phaseSec = (time - config.tickStartFrame) / effectiveFps;
        const float pulse = static_cast<float>(0.5 + 0.5 * std::cos(kTwoPi * phaseSec));
        for (int i = 0; i < spec.slotCount; ++i) {
            if (spec.slotKinds[i] == SlotKind::ColonBulb) {
                out.weights[i][0] *= pulse;
            }
        }
    }

    PowerFlickerConfig pf = config.powerFlicker;
    pf.durationUnits = config.fade.units;
    PowerFlickerEngine::applyToWeights(out, pf, config.powerTrack, time, effectiveFps);
    return out;
}

// ============================================================================
// DateAnimator
// ============================================================================

SlotLayoutSpec DateAnimator::buildSlotSpec(const DateConfig& config) {
    SlotLayoutSpec spec;
    const bool showY = config.showYear || (!config.showMonth && !config.showDay);
    const bool showM = config.showMonth;
    const bool showD = config.showDay;

    SlotKind sepKind = SlotKind::DecimalBulb;
    switch (config.separator) {
        case DateSeparator::DecimalDot: sepKind = SlotKind::DecimalBulb; break;
        case DateSeparator::Colon:      sepKind = SlotKind::ColonBulb;   break;
        case DateSeparator::Space:      sepKind = SlotKind::BlankGap;    break;
    }

    enum class Unit { Year, Month, Day };
    std::array<Unit, 3> units{};
    switch (config.order) {
        case DateOrder::YMD: units = {Unit::Year, Unit::Month, Unit::Day}; break;
        case DateOrder::MDY: units = {Unit::Month, Unit::Day, Unit::Year}; break;
        case DateOrder::DMY: units = {Unit::Day, Unit::Month, Unit::Year}; break;
    }

    const int yearDigits = (config.yearFormat == YearFormat::YY) ? 2 : 4;
    int cursor = 0;
    bool prevUnit = false;

    for (Unit u : units) {
        int count = 0;
        if (u == Unit::Year && showY)       count = yearDigits;
        else if (u == Unit::Month && showM) count = 2;
        else if (u == Unit::Day && showD)   count = 2;

        if (count == 0) continue;
        if (prevUnit) {
            spec.slotKinds[cursor++] = sepKind;
        }
        for (int i = 0; i < count; ++i) {
            spec.slotKinds[cursor++] = SlotKind::DigitTube;
        }
        prevUnit = true;
    }

    spec.slotCount = cursor;
    return spec;
}

CivilDate DateAnimator::evaluateCivilDate(const DateConfig& config, double time) {
    const bool showY = config.showYear || (!config.showMonth && !config.showDay);
    const bool showM = config.showMonth;
    const bool showD = config.showDay;

    double tm = 0.0;
    double yRaw = 0.0;
    const double j = evalContinuousDateJ(config, time, tm, yRaw);

    double slopeJ = 0.0;
    double slopeTM = 0.0;
    double slopeY = 0.0;
    if (!config.stepAtKeyframes) {
        double tmLo = 0.0, yLo = 0.0, tmHi = 0.0, yHi = 0.0;
        const double jLo = evalContinuousDateJ(config, time - kSlopeProbe, tmLo, yLo);
        const double jHi = evalContinuousDateJ(config, time + kSlopeProbe, tmHi, yHi);
        slopeJ  = (jHi - jLo) / (2.0 * kSlopeProbe);
        slopeTM = (tmHi - tmLo) / (2.0 * kSlopeProbe);
        slopeY  = (yHi - yLo) / (2.0 * kSlopeProbe);
    }

    if (showD) {
        const int64_t dayNum = quantizeDirected(j, slopeJ);
        return civilFromDays(dayNum);
    }
    if (showM) {
        const int64_t monthIdx = quantizeDirected(tm, slopeTM);
        const int64_t y = floorDiv(monthIdx, 12);
        const int m = static_cast<int>(monthIdx - y * 12) + 1;
        return {y, m, 1};
    }
    (void)showY;
    const int64_t y = quantizeDirected(yRaw, slopeY);
    return {y, 1, 1};
}

std::array<int, kMaxSlots> DateAnimator::evaluateTargetSlots(const DateConfig& config,
                                                             double time) {
    std::array<int, kMaxSlots> result;
    result.fill(-1);

    const bool showY = config.showYear || (!config.showMonth && !config.showDay);
    const bool showM = config.showMonth;
    const bool showD = config.showDay;
    const CivilDate date = evaluateCivilDate(config, time);

    enum class Unit { Year, Month, Day };
    std::array<Unit, 3> units{};
    switch (config.order) {
        case DateOrder::YMD: units = {Unit::Year, Unit::Month, Unit::Day}; break;
        case DateOrder::MDY: units = {Unit::Month, Unit::Day, Unit::Year}; break;
        case DateOrder::DMY: units = {Unit::Day, Unit::Month, Unit::Year}; break;
    }

    const int sepTarget = (config.separator == DateSeparator::Space) ? -1 : 0;
    const int yearWidth = (config.yearFormat == YearFormat::YY) ? 2 : 4;
    const int64_t displayYear = (config.yearFormat == YearFormat::YY)
                                    ? floorMod(date.year, 100)
                                    : std::abs(date.year);

    int cursor = 0;
    bool prevUnit = false;

    for (Unit u : units) {
        if (u == Unit::Year && showY) {
            if (prevUnit) result[cursor++] = sepTarget;
            writeUnitDigits(displayYear, yearWidth, config.leadingZeros, result, cursor);
            prevUnit = true;
        } else if (u == Unit::Month && showM) {
            if (prevUnit) result[cursor++] = sepTarget;
            writeUnitDigits(date.month, 2, config.leadingZeros, result, cursor);
            prevUnit = true;
        } else if (u == Unit::Day && showD) {
            if (prevUnit) result[cursor++] = sepTarget;
            writeUnitDigits(date.day, 2, config.leadingZeros, result, cursor);
            prevUnit = true;
        }
    }

    return result;
}

TubeWeights DateAnimator::evaluateWeights(const DateConfig& config,
                                          double time,
                                          double fps) {
    const double effectiveFps = (fps > 0.0) ? fps : 24.0;
    const SlotLayoutSpec spec = buildSlotSpec(config);

    double fadeFrames = 0.0;
    double tStart = time;
    double evalTime = time;
    computeFadeWindow(config.fade, time, effectiveFps, fadeFrames, tStart, evalTime);

    const bool hasAnimatedDate = isTrackAnimated(config.yearTrack) ||
                                 isTrackAnimated(config.monthTrack) ||
                                 isTrackAnimated(config.dayTrack);

    std::vector<double> times;
    if (fadeFrames > 1e-6) {
        times.push_back(tStart);
        times.push_back(evalTime);

        collectKeyframesInWindow(config.yearTrack, tStart, evalTime, times);
        collectKeyframesInWindow(config.monthTrack, tStart, evalTime, times);
        collectKeyframesInWindow(config.dayTrack, tStart, evalTime, times);

        bool needsSampling = false;
        if (!config.stepAtKeyframes && hasAnimatedDate) {
            needsSampling = true;
        }
        if (needsSampling) {
            appendSamplingGrid(tStart, evalTime, times);
        }
        sortAndDedupeTimes(times);
    }

    const bool refine = (!config.stepAtKeyframes && hasAnimatedDate);
    TubeWeights out = solveSlotCrossFade(
        spec.slotCount, spec.slotKinds, config.fade, time, effectiveFps, times, refine,
        [&](double t) { return evaluateTargetSlots(config, t); });

    PowerFlickerConfig pf = config.powerFlicker;
    pf.durationUnits = config.fade.units;
    PowerFlickerEngine::applyToWeights(out, pf, config.powerTrack, time, effectiveFps);
    return out;
}

} // namespace nixie
