#pragma once

#include "DigitAnimator.h"

#include <array>
#include <cstdint>

namespace nixie {

enum class HoursMode : int {
    Hours24   = 0, // 00..23
    Hours12   = 1, // 01..12
    Stopwatch = 2, // 00..99 (clamped >= 0)
};

enum class ColonMode : int {
    SteadyOn = 0,
    Blink1Hz = 1,
    Pulse1Hz = 2,
    Off      = 3,
};

struct ClockConfig {
    ParamTrack hoursTrack        = ParamTrack::constant(12.0);
    ParamTrack minutesTrack      = ParamTrack::constant(34.0);
    ParamTrack secondsTrack      = ParamTrack::constant(56.0);
    ParamTrack millisecondsTrack = ParamTrack::constant(0.0);

    ParamTrack autoTickRateTrack = ParamTrack::constant(0.0);
    double tickStartFrame        = 0.0;

    bool showHours               = true;
    bool showMinutes             = true;
    bool showSeconds             = true;
    int fractionalDigits         = 0; // 0..3

    HoursMode hoursMode          = HoursMode::Hours24;
    bool leadingZeros            = true; // Applies to leftmost visible unit only
    ColonMode colonMode          = ColonMode::SteadyOn;
    bool stepAtKeyframes         = false;

    ParamTrack powerTrack        = ParamTrack::constant(1.0);
    PowerFlickerConfig powerFlicker;
    FadeSettings fade;
};

enum class DateOrder : int {
    YMD = 0,
    MDY = 1,
    DMY = 2,
};

enum class YearFormat : int {
    YYYY = 0,
    YY   = 1,
};

enum class DateSeparator : int {
    DecimalDot = 0,
    Colon      = 1,
    Space      = 2,
};

struct DateConfig {
    ParamTrack yearTrack  = ParamTrack::constant(1969.0);
    ParamTrack monthTrack = ParamTrack::constant(7.0);
    ParamTrack dayTrack   = ParamTrack::constant(20.0);

    bool showYear             = true;
    bool showMonth            = true;
    bool showDay              = true;
    DateOrder order           = DateOrder::YMD;
    YearFormat yearFormat     = YearFormat::YYYY;
    DateSeparator separator   = DateSeparator::DecimalDot;
    bool leadingZeros         = true;
    bool stepAtKeyframes      = false;

    ParamTrack powerTrack     = ParamTrack::constant(1.0);
    PowerFlickerConfig powerFlicker;
    FadeSettings fade;
};

struct CivilDate {
    int64_t year = 1970;
    int month    = 1; // 1..12
    int day      = 1; // 1..31
};

struct SlotLayoutSpec {
    int slotCount = 0;
    std::array<SlotKind, kMaxSlots> slotKinds{};

    SlotLayoutSpec() {
        slotKinds.fill(SlotKind::DigitTube);
    }
};

// Exact proleptic Gregorian calendar conversions (Howard Hinnant algorithm).
int64_t daysFromCivil(int64_t year, int month, int day);
CivilDate civilFromDays(int64_t daysSinceEpoch);

class ClockAnimator {
public:
    static SlotLayoutSpec buildSlotSpec(const ClockConfig& config);

    static double evaluateTotalSeconds(const ClockConfig& config,
                                       double time,
                                       double fps);

    static std::array<int, kMaxSlots> evaluateTargetSlots(const ClockConfig& config,
                                                          double time,
                                                          double fps);

    static TubeWeights evaluateWeights(const ClockConfig& config,
                                       double time,
                                       double fps);
};

class DateAnimator {
public:
    static SlotLayoutSpec buildSlotSpec(const DateConfig& config);

    static CivilDate evaluateCivilDate(const DateConfig& config,
                                       double time);

    static std::array<int, kMaxSlots> evaluateTargetSlots(const DateConfig& config,
                                                          double time);

    static TubeWeights evaluateWeights(const DateConfig& config,
                                       double time,
                                       double fps);
};

} // namespace nixie
