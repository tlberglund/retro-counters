#include "TimeDateAnimator.h"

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

nixie::ParamTrack linearTrack(std::vector<nixie::Keyframe> kfs) {
    nixie::ParamTrack t;
    t.keyframes = std::move(kfs);
    t.constantValue = t.keyframes.empty() ? 0.0 : t.keyframes.front().value;
    return t;
}

int activeDigitOfSlot(const nixie::TubeWeights& w, int slot) {
    int best = -1;
    float bestVal = 0.0f;
    for (int d = 0; d < nixie::kNumDigits; ++d) {
        if (w.weights[slot][d] > bestVal) {
            bestVal = w.weights[slot][d];
            best = d;
        }
    }
    return (bestVal > 0.5f) ? best : -1;
}

void expectSlots(const std::array<int, nixie::kMaxSlots>& got,
                 const std::vector<int>& expected,
                 const char* label) {
    for (size_t i = 0; i < expected.size(); ++i) {
        if (got[i] != expected[i]) {
            std::fprintf(stderr, "FAIL: %s slot %zu got %d expected %d\n",
                         label, i, got[i], expected[i]);
            std::exit(1);
        }
    }
}

void testClockForwardAndBackwardRollover() {
    // Forward: 12:59:58 at f=0 -> 13:00:02 at f=96 (24 fps => 1 sec per 24 frames)
    nixie::ClockConfig fwd;
    fwd.hoursTrack   = linearTrack({{0.0, 12.0}, {96.0, 13.0}});
    fwd.minutesTrack = linearTrack({{0.0, 59.0}, {96.0,  0.0}});
    fwd.secondsTrack = linearTrack({{0.0, 58.0}, {96.0,  2.0}});
    fwd.fade.duration = 6.0;
    fwd.fade.curve = nixie::FadeCurve::Linear;
    fwd.fade.alignment = nixie::FadeAlignment::FinishAtChange;

    auto spec = nixie::ClockAnimator::buildSlotSpec(fwd);
    check(spec.slotCount == 8, "HH:MM:SS has 8 slots");
    check(spec.slotKinds[2] == nixie::SlotKind::ColonBulb &&
          spec.slotKinds[5] == nixie::SlotKind::ColonBulb,
          "HH:MM:SS colons at slots 2 and 5");

    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(fwd,  0.0, 24.0), {1,2, 0, 5,9, 0, 5,8}, "fwd f=0");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(fwd, 24.0, 24.0), {1,2, 0, 5,9, 0, 5,9}, "fwd f=24");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(fwd, 48.0, 24.0), {1,3, 0, 0,0, 0, 0,0}, "fwd f=48");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(fwd, 72.0, 24.0), {1,3, 0, 0,0, 0, 0,1}, "fwd f=72");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(fwd, 96.0, 24.0), {1,3, 0, 0,0, 0, 0,2}, "fwd f=96");

    // Mid-fade into 13:00:00 at f=45 (3 frames before 48 with 6-frame Linear FinishAtChange fade)
    auto mid = nixie::ClockAnimator::evaluateWeights(fwd, 45.0, 24.0);
    checkNear(mid.weights[0][1], 1.0, 1e-4, "unchanged hour tens stays 1.0");
    checkNear(mid.weights[1][2], 0.5, 0.05, "hour ones '2' fading out at 50%");
    checkNear(mid.weights[1][3], 0.5, 0.05, "hour ones '3' fading in at 50%");
    checkNear(mid.weights[2][0], 1.0, 1e-4, "steady colon stays 1.0");
    checkNear(mid.weights[7][9], 0.5, 0.05, "sec ones '9' fading out at 50%");
    checkNear(mid.weights[7][0], 0.5, 0.05, "sec ones '0' fading in at 50%");

    // Arrived cleanly at f=48
    auto at48 = nixie::ClockAnimator::evaluateWeights(fwd, 48.0, 24.0);
    checkNear(at48.weights[1][3], 1.0, 1e-4, "hour ones arrived at 3");
    checkNear(at48.weights[7][0], 1.0, 1e-4, "sec ones arrived at 0");

    // Backward: 00:01:02 at f=0 -> 00:00:58 at f=96 (24 fps)
    nixie::ClockConfig bwd;
    bwd.hoursTrack   = linearTrack({{0.0, 0.0}, {96.0,  0.0}});
    bwd.minutesTrack = linearTrack({{0.0, 1.0}, {96.0,  0.0}});
    bwd.secondsTrack = linearTrack({{0.0, 2.0}, {96.0, 58.0}});
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(bwd,  0.0, 24.0), {0,0, 0, 0,1, 0, 0,2}, "bwd f=0");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(bwd, 23.0, 24.0), {0,0, 0, 0,1, 0, 0,2}, "bwd f=23 holds 02");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(bwd, 24.0, 24.0), {0,0, 0, 0,1, 0, 0,1}, "bwd f=24");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(bwd, 48.0, 24.0), {0,0, 0, 0,1, 0, 0,0}, "bwd f=48");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(bwd, 72.0, 24.0), {0,0, 0, 0,0, 0, 5,9}, "bwd f=72");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(bwd, 96.0, 24.0), {0,0, 0, 0,0, 0, 5,8}, "bwd f=96");
}

void testClockSteppedAndAutoTick() {
    // Stepped beat jumps
    nixie::ClockConfig stepped;
    stepped.hoursTrack   = linearTrack({{0.0,  9.0}, {60.0, 14.0}});
    stepped.minutesTrack = linearTrack({{0.0, 30.0}, {60.0, 45.0}});
    stepped.secondsTrack = nixie::ParamTrack::constant(0.0);
    stepped.stepAtKeyframes = true;
    stepped.fade.duration = 6.0;
    stepped.fade.curve = nixie::FadeCurve::Linear;
    stepped.fade.alignment = nixie::FadeAlignment::FinishAtChange;

    auto f30 = nixie::ClockAnimator::evaluateWeights(stepped, 30.0, 24.0);
    check(activeDigitOfSlot(f30, 0) == 0 && activeDigitOfSlot(f30, 1) == 9 &&
          activeDigitOfSlot(f30, 3) == 3 && activeDigitOfSlot(f30, 4) == 0,
          "stepped clock holds 09:30:00 at f=30");
    auto f57 = nixie::ClockAnimator::evaluateWeights(stepped, 57.0, 24.0);
    checkNear(f57.weights[1][9], 0.5, 0.05, "stepped clock cross-fading 9->4 at f=57");
    checkNear(f57.weights[1][4], 0.5, 0.05, "stepped clock cross-fading into 4 at f=57");
    auto f60 = nixie::ClockAnimator::evaluateWeights(stepped, 60.0, 24.0);
    check(activeDigitOfSlot(f60, 0) == 1 && activeDigitOfSlot(f60, 1) == 4 &&
          activeDigitOfSlot(f60, 3) == 4 && activeDigitOfSlot(f60, 4) == 5,
          "stepped clock lands cleanly on 14:45:00 at f=60");

    // Live 1x Auto-Tick
    nixie::ClockConfig live;
    live.hoursTrack = nixie::ParamTrack::constant(12.0);
    live.minutesTrack = nixie::ParamTrack::constant(0.0);
    live.secondsTrack = nixie::ParamTrack::constant(0.0);
    live.autoTickRateTrack = nixie::ParamTrack::constant(1.0);
    live.tickStartFrame = 0.0;

    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(live,    0.0, 24.0), {1,2, 0, 0,0, 0, 0,0}, "live f=0");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(live,   24.0, 24.0), {1,2, 0, 0,0, 0, 0,1}, "live f=24");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(live, 1440.0, 24.0), {1,2, 0, 0,1, 0, 0,0}, "live f=1440");

    // Negative Auto-Tick across 00:00:00 in 24h, 12h, and Stopwatch modes
    nixie::ClockConfig cd;
    cd.hoursTrack = nixie::ParamTrack::constant(0.0);
    cd.minutesTrack = nixie::ParamTrack::constant(0.0);
    cd.secondsTrack = nixie::ParamTrack::constant(2.0);
    cd.autoTickRateTrack = nixie::ParamTrack::constant(-1.0);
    cd.tickStartFrame = 0.0;

    cd.hoursMode = nixie::HoursMode::Hours24;
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(cd, 48.0, 24.0), {0,0, 0, 0,0, 0, 0,0}, "cd 24h f=48");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(cd, 72.0, 24.0), {2,3, 0, 5,9, 0, 5,9}, "cd 24h wraps to 23:59:59");

    cd.hoursMode = nixie::HoursMode::Hours12;
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(cd, 48.0, 24.0), {1,2, 0, 0,0, 0, 0,0}, "cd 12h midnight is 12:00:00");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(cd, 72.0, 24.0), {1,1, 0, 5,9, 0, 5,9}, "cd 12h wraps to 11:59:59");

    cd.hoursMode = nixie::HoursMode::Stopwatch;
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(cd, 72.0, 24.0), {0,0, 0, 0,0, 0, 0,0}, "cd stopwatch clamps at 00:00:00");
}

void testClockModesUnitsAndColons() {
    // 12-Hour wrapping 13 -> 01 and Leading Zeros off -> ' 1:05:00'
    nixie::ClockConfig c12;
    c12.hoursTrack = nixie::ParamTrack::constant(13.0);
    c12.minutesTrack = nixie::ParamTrack::constant(5.0);
    c12.secondsTrack = nixie::ParamTrack::constant(0.0);
    c12.hoursMode = nixie::HoursMode::Hours12;
    c12.leadingZeros = true;
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(c12, 0.0, 24.0), {0,1, 0, 0,5, 0, 0,0}, "12h 13:05 leading zeros on");
    c12.leadingZeros = false;
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(c12, 0.0, 24.0), {-1,1, 0, 0,5, 0, 0,0}, "12h 13:05 leading zeros off (leftmost only)");

    // Stopwatch 25:04:09
    nixie::ClockConfig sw;
    sw.hoursTrack = nixie::ParamTrack::constant(25.0);
    sw.minutesTrack = nixie::ParamTrack::constant(4.0);
    sw.secondsTrack = nixie::ParamTrack::constant(9.0);
    sw.hoursMode = nixie::HoursMode::Stopwatch;
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(sw, 0.0, 24.0), {2,5, 0, 0,4, 0, 0,9}, "stopwatch 25:04:09");

    // MM:SS.dd with Show Hours = false and fractionalDigits = 2
    nixie::ClockConfig mmssdd;
    mmssdd.showHours = false;
    mmssdd.showMinutes = true;
    mmssdd.showSeconds = true;
    mmssdd.fractionalDigits = 2;
    mmssdd.hoursTrack = nixie::ParamTrack::constant(0.0);
    mmssdd.minutesTrack = nixie::ParamTrack::constant(9.0);
    mmssdd.secondsTrack = nixie::ParamTrack::constant(5.0);
    mmssdd.millisecondsTrack = nixie::ParamTrack::constant(70.0);
    mmssdd.leadingZeros = false;

    auto spec = nixie::ClockAnimator::buildSlotSpec(mmssdd);
    check(spec.slotCount == 8, "MM:SS.dd has 8 slots");
    check(spec.slotKinds[2] == nixie::SlotKind::ColonBulb, "MM:SS.dd colon at slot 2");
    check(spec.slotKinds[5] == nixie::SlotKind::DecimalBulb, "MM:SS.dd decimal at slot 5");
    expectSlots(nixie::ClockAnimator::evaluateTargetSlots(mmssdd, 0.0, 24.0),
                {-1,9, 0, 0,5, 0, 0,7}, "MM:SS.dd ' 9:05.07'");

    // Fallback when all toggles off and frac == 0 -> shows SS
    nixie::ClockConfig fallback;
    fallback.showHours = false;
    fallback.showMinutes = false;
    fallback.showSeconds = false;
    fallback.fractionalDigits = 0;
    check(nixie::ClockAnimator::buildSlotSpec(fallback).slotCount == 2, "all-off clock falls back to SS");

    // Colon modes: Off, Blink1Hz, Pulse1Hz
    nixie::ClockConfig col;
    col.fade.duration = 0.0;
    col.colonMode = nixie::ColonMode::Off;
    auto wOff = nixie::ClockAnimator::evaluateWeights(col, 0.0, 24.0);
    checkNear(wOff.weights[2][0], 0.0, 1e-5, "Colon Off weight is 0");
    checkNear(wOff.weights[5][0], 0.0, 1e-5, "Colon Off second colon is 0");

    col.colonMode = nixie::ColonMode::Blink1Hz;
    checkNear(nixie::ClockAnimator::evaluateWeights(col,  0.0, 24.0).weights[2][0], 1.0, 1e-5, "Blink1Hz f=0 on");
    checkNear(nixie::ClockAnimator::evaluateWeights(col, 11.0, 24.0).weights[2][0], 1.0, 1e-5, "Blink1Hz f=11 on");
    checkNear(nixie::ClockAnimator::evaluateWeights(col, 12.0, 24.0).weights[2][0], 0.0, 1e-5, "Blink1Hz f=12 off");
    checkNear(nixie::ClockAnimator::evaluateWeights(col, 24.0, 24.0).weights[2][0], 1.0, 1e-5, "Blink1Hz f=24 on");

    col.colonMode = nixie::ColonMode::Pulse1Hz;
    checkNear(nixie::ClockAnimator::evaluateWeights(col,  0.0, 24.0).weights[2][0], 1.0, 1e-5, "Pulse1Hz f=0 peak");
    checkNear(nixie::ClockAnimator::evaluateWeights(col,  6.0, 24.0).weights[2][0], 0.5, 1e-5, "Pulse1Hz f=6 mid");
    checkNear(nixie::ClockAnimator::evaluateWeights(col, 12.0, 24.0).weights[2][0], 0.0, 1e-5, "Pulse1Hz f=12 trough");
    checkNear(nixie::ClockAnimator::evaluateWeights(col, 18.0, 24.0).weights[2][0], 0.5, 1e-5, "Pulse1Hz f=18 mid");
    checkNear(nixie::ClockAnimator::evaluateWeights(col, 24.0, 24.0).weights[2][0], 1.0, 1e-5, "Pulse1Hz f=24 peak");

    // Display Power off dims pulsing colon to 0
    col.powerTrack = nixie::ParamTrack::constant(0.0);
    checkNear(nixie::ClockAnimator::evaluateWeights(col,  0.0, 24.0).weights[2][0], 0.0, 1e-5, "Pulse1Hz respects Display Power off");
}

void testDateCalendarAndRollovers() {
    // Round-trip sanity check for Howard Hinnant Gregorian math
    check(nixie::daysFromCivil(1970, 1, 1) == 0, "1970-01-01 is day 0");
    auto c0 = nixie::civilFromDays(0);
    check(c0.year == 1970 && c0.month == 1 && c0.day == 1, "civilFromDays(0) is 1970-01-01");

    // Leap year 2024: 2024-02-28 -> 2024-03-01 passes through 2024-02-29
    nixie::DateConfig leap2024;
    leap2024.yearTrack  = nixie::ParamTrack::constant(2024.0);
    leap2024.monthTrack = linearTrack({{0.0, 2.0}, {48.0, 3.0}});
    leap2024.dayTrack   = linearTrack({{0.0, 28.0}, {48.0, 1.0}});
    auto d0 = nixie::DateAnimator::evaluateCivilDate(leap2024, 0.0);
    auto d24 = nixie::DateAnimator::evaluateCivilDate(leap2024, 24.0);
    auto d48 = nixie::DateAnimator::evaluateCivilDate(leap2024, 48.0);
    check(d0.year == 2024 && d0.month == 2 && d0.day == 28, "2024 leap f=0 is 02-28");
    check(d24.year == 2024 && d24.month == 2 && d24.day == 29, "2024 leap f=24 is 02-29");
    check(d48.year == 2024 && d48.month == 3 && d48.day == 1, "2024 leap f=48 is 03-01");

    // Backward leap year: 2024-03-01 -> 2024-02-28 passes through 2024-02-29
    nixie::DateConfig bwdLeap;
    bwdLeap.yearTrack  = nixie::ParamTrack::constant(2024.0);
    bwdLeap.monthTrack = linearTrack({{0.0, 3.0}, {48.0, 2.0}});
    bwdLeap.dayTrack   = linearTrack({{0.0, 1.0}, {48.0, 28.0}});
    auto b0 = nixie::DateAnimator::evaluateCivilDate(bwdLeap, 0.0);
    auto b24 = nixie::DateAnimator::evaluateCivilDate(bwdLeap, 24.0);
    auto b48 = nixie::DateAnimator::evaluateCivilDate(bwdLeap, 48.0);
    check(b0.year == 2024 && b0.month == 3 && b0.day == 1, "bwd leap f=0 is 03-01");
    check(b24.year == 2024 && b24.month == 2 && b24.day == 29, "bwd leap f=24 is 02-29");
    check(b48.year == 2024 && b48.month == 2 && b48.day == 28, "bwd leap f=48 is 02-28");

    // Non-leap year 2025: 2025-02-28 -> 2025-03-01 NEVER visits Feb 29
    nixie::DateConfig nonLeap2025;
    nonLeap2025.yearTrack  = nixie::ParamTrack::constant(2025.0);
    nonLeap2025.monthTrack = linearTrack({{0.0, 2.0}, {48.0, 3.0}});
    nonLeap2025.dayTrack   = linearTrack({{0.0, 28.0}, {48.0, 1.0}});
    for (int f = 0; f <= 48; ++f) {
        auto cd = nixie::DateAnimator::evaluateCivilDate(nonLeap2025, static_cast<double>(f));
        check(!(cd.month == 2 && cd.day == 29), "2025 never visits Feb 29");
    }
    auto n48 = nixie::DateAnimator::evaluateCivilDate(nonLeap2025, 48.0);
    check(n48.year == 2025 && n48.month == 3 && n48.day == 1, "2025 f=48 is 03-01");

    // Century rules: 1900 is NOT a leap year, 2000 IS a leap year
    check(nixie::daysFromCivil(1900, 3, 1) - nixie::daysFromCivil(1900, 2, 28) == 1,
          "1900 is not a leap year (1 day between Feb 28 and Mar 1)");
    check(nixie::daysFromCivil(2000, 3, 1) - nixie::daysFromCivil(2000, 2, 28) == 2,
          "2000 is a leap year (2 days between Feb 28 and Mar 1)");

    nixie::DateConfig y1900;
    y1900.yearTrack  = nixie::ParamTrack::constant(1900.0);
    y1900.monthTrack = linearTrack({{0.0, 2.0}, {48.0, 3.0}});
    y1900.dayTrack   = linearTrack({{0.0, 28.0}, {48.0, 1.0}});
    for (int f = 0; f <= 48; ++f) {
        auto cd = nixie::DateAnimator::evaluateCivilDate(y1900, static_cast<double>(f));
        check(!(cd.month == 2 && cd.day == 29), "1900 never visits Feb 29");
    }

    nixie::DateConfig y2000;
    y2000.yearTrack  = nixie::ParamTrack::constant(2000.0);
    y2000.monthTrack = linearTrack({{0.0, 2.0}, {48.0, 3.0}});
    y2000.dayTrack   = linearTrack({{0.0, 28.0}, {48.0, 1.0}});
    auto c2000Mid = nixie::DateAnimator::evaluateCivilDate(y2000, 24.0);
    check(c2000Mid.year == 2000 && c2000Mid.month == 2 && c2000Mid.day == 29, "2000 visits Feb 29");

    // Year rollover: 1999-12-31 -> 2000-01-01
    nixie::DateConfig y2k;
    y2k.yearTrack  = linearTrack({{0.0, 1999.0}, {48.0, 2000.0}});
    y2k.monthTrack = linearTrack({{0.0,   12.0}, {48.0,    1.0}});
    y2k.dayTrack   = linearTrack({{0.0,   31.0}, {48.0,    1.0}});
    y2k.fade.duration = 6.0;
    y2k.fade.curve = nixie::FadeCurve::Linear;
    y2k.fade.alignment = nixie::FadeAlignment::FinishAtChange;

    expectSlots(nixie::DateAnimator::evaluateTargetSlots(y2k, 0.0),  {1,9,9,9, 0, 1,2, 0, 3,1}, "y2k f=0");
    expectSlots(nixie::DateAnimator::evaluateTargetSlots(y2k, 48.0), {2,0,0,0, 0, 0,1, 0, 0,1}, "y2k f=48");
    auto y2kMid = nixie::DateAnimator::evaluateWeights(y2k, 45.0, 24.0);
    checkNear(y2kMid.weights[0][1], 0.5, 0.05, "y2k year thousands '1' fading out");
    checkNear(y2kMid.weights[0][2], 0.5, 0.05, "y2k year thousands '2' fading in");
    checkNear(y2kMid.weights[9][1], 1.0, 1e-4, "y2k unchanged day ones '1' stays 1.0");
}

void testDateFormatsOrdersSeparatorsAndStepping() {
    // MDY, YY, DecimalDot: 1969-07-20 -> 07.20.69
    nixie::DateConfig us;
    us.yearTrack = nixie::ParamTrack::constant(1969.0);
    us.monthTrack = nixie::ParamTrack::constant(7.0);
    us.dayTrack = nixie::ParamTrack::constant(20.0);
    us.order = nixie::DateOrder::MDY;
    us.yearFormat = nixie::YearFormat::YY;
    us.separator = nixie::DateSeparator::DecimalDot;

    auto usSpec = nixie::DateAnimator::buildSlotSpec(us);
    check(usSpec.slotCount == 8, "MM.DD.YY has 8 slots");
    check(usSpec.slotKinds[2] == nixie::SlotKind::DecimalBulb &&
          usSpec.slotKinds[5] == nixie::SlotKind::DecimalBulb, "DecimalDot separators");
    expectSlots(nixie::DateAnimator::evaluateTargetSlots(us, 0.0), {0,7, 0, 2,0, 0, 6,9}, "MDY YY 07.20.69");

    // DMY, YYYY, Colon: 20:07:1969
    nixie::DateConfig eu = us;
    eu.order = nixie::DateOrder::DMY;
    eu.yearFormat = nixie::YearFormat::YYYY;
    eu.separator = nixie::DateSeparator::Colon;
    auto euSpec = nixie::DateAnimator::buildSlotSpec(eu);
    check(euSpec.slotCount == 10, "DD:MM:YYYY has 10 slots");
    check(euSpec.slotKinds[2] == nixie::SlotKind::ColonBulb &&
          euSpec.slotKinds[5] == nixie::SlotKind::ColonBulb, "Colon separators");
    expectSlots(nixie::DateAnimator::evaluateTargetSlots(eu, 0.0), {2,0, 0, 0,7, 0, 1,9,6,9}, "DMY YYYY 20:07:1969");

    // Space separator uses BlankGap with zero weight
    nixie::DateConfig sp = us;
    sp.order = nixie::DateOrder::YMD;
    sp.yearFormat = nixie::YearFormat::YYYY;
    sp.separator = nixie::DateSeparator::Space;
    auto spSpec = nixie::DateAnimator::buildSlotSpec(sp);
    check(spSpec.slotKinds[4] == nixie::SlotKind::BlankGap &&
          spSpec.slotKinds[7] == nixie::SlotKind::BlankGap, "Space uses BlankGap");
    auto spW = nixie::DateAnimator::evaluateWeights(sp, 0.0, 24.0);
    checkNear(spW.weights[4][0], 0.0, 1e-6, "BlankGap has zero weight");

    // Partial subset: Show Year + Show Month only (no trailing separator)
    nixie::DateConfig ym;
    ym.yearTrack = nixie::ParamTrack::constant(2026.0);
    ym.monthTrack = nixie::ParamTrack::constant(12.0);
    ym.showYear = true;
    ym.showMonth = true;
    ym.showDay = false;
    ym.order = nixie::DateOrder::YMD;
    ym.yearFormat = nixie::YearFormat::YYYY;
    ym.separator = nixie::DateSeparator::DecimalDot;
    auto ymSpec = nixie::DateAnimator::buildSlotSpec(ym);
    check(ymSpec.slotCount == 7, "YYYY.MM has 7 slots");
    check(ymSpec.slotKinds[4] == nixie::SlotKind::DecimalBulb, "single separator at slot 4");
    expectSlots(nixie::DateAnimator::evaluateTargetSlots(ym, 0.0), {2,0,2,6, 0, 1,2}, "YYYY.MM 2026.12");

    // Step at Keyframes on Date
    nixie::DateConfig stepDate;
    stepDate.yearTrack  = linearTrack({{0.0, 1969.0}, {60.0, 2026.0}});
    stepDate.monthTrack = linearTrack({{0.0,    7.0}, {60.0,   12.0}});
    stepDate.dayTrack   = linearTrack({{0.0,   20.0}, {60.0,   30.0}});
    stepDate.stepAtKeyframes = true;
    stepDate.fade.duration = 6.0;
    stepDate.fade.curve = nixie::FadeCurve::Linear;
    stepDate.fade.alignment = nixie::FadeAlignment::FinishAtChange;

    auto d30 = nixie::DateAnimator::evaluateWeights(stepDate, 30.0, 24.0);
    check(activeDigitOfSlot(d30, 0) == 1 && activeDigitOfSlot(d30, 1) == 9 &&
          activeDigitOfSlot(d30, 2) == 6 && activeDigitOfSlot(d30, 3) == 9,
          "stepped date holds 1969 at f=30");
    auto d60 = nixie::DateAnimator::evaluateWeights(stepDate, 60.0, 24.0);
    check(activeDigitOfSlot(d60, 0) == 2 && activeDigitOfSlot(d60, 1) == 0 &&
          activeDigitOfSlot(d60, 2) == 2 && activeDigitOfSlot(d60, 3) == 6,
          "stepped date lands on 2026 at f=60");
}

void testRandomAccessDeterminism() {
    nixie::ClockConfig clk;
    clk.hoursTrack   = linearTrack({{0.0, 12.0}, {96.0, 13.0}});
    clk.minutesTrack = linearTrack({{0.0, 59.0}, {96.0,  0.0}});
    clk.secondsTrack = linearTrack({{0.0, 58.0}, {96.0,  2.0}});
    clk.colonMode    = nixie::ColonMode::Pulse1Hz;
    clk.fade.duration = 8.0;
    clk.fade.curve = nixie::FadeCurve::PhysicalNixie;

    nixie::DateConfig dt;
    dt.yearTrack  = linearTrack({{0.0, 1999.0}, {96.0, 2000.0}});
    dt.monthTrack = linearTrack({{0.0,   12.0}, {96.0,    1.0}});
    dt.dayTrack   = linearTrack({{0.0,   30.0}, {96.0,    2.0}});
    dt.fade.duration = 8.0;
    dt.fade.curve = nixie::FadeCurve::PhysicalNixie;

    const std::vector<double> seqFrames = {0, 12, 24, 36, 45, 48, 60, 72, 96};
    const std::vector<double> scrFrames = {96, 45, 0, 72, 12, 60, 48, 24, 36};

    std::vector<nixie::TubeWeights> clkSeq, dtSeq;
    for (double f : seqFrames) {
        clkSeq.push_back(nixie::ClockAnimator::evaluateWeights(clk, f, 24.0));
        dtSeq.push_back(nixie::DateAnimator::evaluateWeights(dt, f, 24.0));
    }

    for (double f : scrFrames) {
        size_t idx = 0;
        while (seqFrames[idx] != f) ++idx;
        const auto cw = nixie::ClockAnimator::evaluateWeights(clk, f, 24.0);
        const auto dw = nixie::DateAnimator::evaluateWeights(dt, f, 24.0);
        for (int s = 0; s < cw.activeDigitCount; ++s) {
            for (int d = 0; d < nixie::kNumDigits; ++d) {
                checkNear(cw.weights[s][d], clkSeq[idx].weights[s][d], 1e-6, "clock random access matches sequential");
            }
        }
        for (int s = 0; s < dw.activeDigitCount; ++s) {
            for (int d = 0; d < nixie::kNumDigits; ++d) {
                checkNear(dw.weights[s][d], dtSeq[idx].weights[s][d], 1e-6, "date random access matches sequential");
            }
        }
    }
}

} // namespace

int main() {
    testClockForwardAndBackwardRollover();
    testClockSteppedAndAutoTick();
    testClockModesUnitsAndColons();
    testDateCalendarAndRollovers();
    testDateFormatsOrdersSeparatorsAndStepping();
    testRandomAccessDeterminism();
    std::printf("PASS: test_time_date\n");
    return 0;
}
