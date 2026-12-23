#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/PrintTime.hpp"

#include <stdlib.h>
#include <time.h>

#include <cstdlib>
#include <ctime>
#include <optional>
#include <string>
#include <vector>

using namespace Slic3r;

namespace {

std::time_t local_time(int year, int month, int day, int hour, int minute)
{
    std::tm tm{};
    tm.tm_year  = year - 1900;
    tm.tm_mon   = month - 1;
    tm.tm_mday  = day;
    tm.tm_hour  = hour;
    tm.tm_min   = minute;
    tm.tm_isdst = -1;
    return std::mktime(&tm);
}

int minute_of_day(std::time_t time)
{
    const std::tm tm = *std::localtime(&time);
    return tm.tm_hour * 60 + tm.tm_min;
}

PrintTime::FinishInput input_at(std::time_t now, double print_seconds)
{
    PrintTime::FinishInput input;
    input.now           = now;
    input.print_seconds = print_seconds;
    return input;
}

#ifndef _WIN32
// Runs a test in Central European time, whatever the machine is set to.
class ScopedCentralEuropeanTime
{
public:
    ScopedCentralEuropeanTime()
    {
        if (const char* previous = std::getenv("TZ"))
            m_previous = previous;
        setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
        tzset();
    }
    ~ScopedCentralEuropeanTime()
    {
        if (m_previous)
            setenv("TZ", m_previous->c_str(), 1);
        else
            unsetenv("TZ");
        tzset();
    }

private:
    std::optional<std::string> m_previous;
};
#endif

} // namespace

TEST_CASE("Print durations round to whole minutes", "[PrintTime]")
{
    struct Case { double seconds; int days; int hours; int minutes; };
    const Case c = GENERATE(Case{9288., 0, 2, 35}, Case{7170., 0, 2, 0}, Case{7169., 0, 1, 59}, Case{12., 0, 0, 1},
                            Case{0., 0, 0, 0}, Case{-5., 0, 0, 0}, Case{180000., 2, 2, 0});
    CAPTURE(c.seconds);

    const PrintTime::Duration duration = PrintTime::round_to_minutes(c.seconds);
    CHECK(duration.days == c.days);
    CHECK(duration.hours == c.hours);
    CHECK(duration.minutes == c.minutes);
}

TEST_CASE("A print started now finishes after its print time", "[PrintTime]")
{
    const std::time_t now = local_time(2026, 6, 10, 10, 39);

    const PrintTime::FinishTime finish = PrintTime::compute_finish(input_at(now, 9300.));
    CHECK(finish.start == now);
    CHECK(finish.start_day_offset == 0);
    CHECK(minute_of_day(finish.finish) == 13 * 60 + 14);
    CHECK(finish.finish_day_offset == 0);
}

TEST_CASE("The shown start and duration add up to the shown finish", "[PrintTime]")
{
    // 2 h 34 min 50 s is shown as 2 h 35 min.
    const PrintTime::FinishTime finish = PrintTime::compute_finish(input_at(local_time(2026, 6, 10, 10, 39), 9290.));
    CHECK(minute_of_day(finish.finish) == 13 * 60 + 14);
}

TEST_CASE("The finish day counts calendar days from today", "[PrintTime]")
{
    SECTION("past midnight is tomorrow") {
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input_at(local_time(2026, 6, 10, 22, 30), 7200.));
        CHECK(minute_of_day(finish.finish) == 30);
        CHECK(finish.finish_day_offset == 1);
    }
    SECTION("a print of 50 hours ends two days later") {
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input_at(local_time(2026, 6, 10, 10, 0), 180000.));
        CHECK(minute_of_day(finish.finish) == 12 * 60);
        CHECK(finish.finish_day_offset == 2);
    }
    SECTION("the count continues over the end of the year") {
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input_at(local_time(2026, 12, 31, 23, 0), 7200.));
        CHECK(finish.finish_day_offset == 1);
    }
}

TEST_CASE("A chosen start time that has passed is tomorrow", "[PrintTime]")
{
    // Seconds into the minute, so the current minute itself still has to count as today.
    PrintTime::FinishInput input = input_at(local_time(2026, 6, 10, 10, 39) + 42, 3600.);

    SECTION("earlier today") {
        input.start_minute_of_day = 8 * 60;
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input);
        CHECK(finish.start_day_offset == 1);
        CHECK(minute_of_day(finish.start) == 8 * 60);
        CHECK(finish.finish_day_offset == 1);
        CHECK(minute_of_day(finish.finish) == 9 * 60);
    }
    SECTION("the current minute") {
        input.start_minute_of_day = 10 * 60 + 39;
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input);
        CHECK(finish.start_day_offset == 0);
        CHECK(minute_of_day(finish.finish) == 11 * 60 + 39);
    }
    SECTION("later today") {
        input.start_minute_of_day = 23 * 60 + 30;
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input);
        CHECK(finish.start_day_offset == 0);
        CHECK(finish.finish_day_offset == 1);
        CHECK(minute_of_day(finish.finish) == 30);
    }
}

TEST_CASE("Warm-up time is added only when it is known", "[PrintTime]")
{
    const std::time_t      now   = local_time(2026, 6, 10, 10, 0);
    PrintTime::FinishInput input = input_at(now, 3600.);

    SECTION("known") {
        input.warmup_seconds = 420.;
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input);
        CHECK(finish.finish - now == 67 * 60);
        CHECK_FALSE(finish.excludes_warmup);
    }
    SECTION("unknown") {
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input);
        CHECK(finish.finish - now == 60 * 60);
        CHECK(finish.excludes_warmup);
    }
}

#ifndef _WIN32
TEST_CASE("The finish time follows daylight saving changes", "[PrintTime]")
{
    const ScopedCentralEuropeanTime timezone;

    SECTION("the clock goes forward during the print") {
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input_at(local_time(2027, 3, 28, 1, 30), 3600.));
        CHECK(minute_of_day(finish.finish) == 3 * 60 + 30);
    }
    SECTION("the clock goes back during the print") {
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input_at(local_time(2027, 10, 31, 0, 30), 14400.));
        CHECK(minute_of_day(finish.finish) == 3 * 60 + 30);
        CHECK(finish.finish_day_offset == 0);
    }
    SECTION("tomorrow is one day later when the night in between is an hour short") {
        PrintTime::FinishInput input = input_at(local_time(2027, 3, 27, 23, 30), 60.);
        input.start_minute_of_day    = 23 * 60;
        const PrintTime::FinishTime finish = PrintTime::compute_finish(input);
        CHECK(finish.start_day_offset == 1);
        CHECK(minute_of_day(finish.start) == 23 * 60);
    }
}
#endif

namespace {

PrintTime::SliceSnapshot snapshot(double seconds)
{
    PrintTime::SliceSnapshot result;
    result.total_seconds    = seconds;
    result.filament_grams   = 10.;
    result.cost             = 0.25;
    result.config           = DynamicPrintConfig::full_print_config();
    result.printer_preset   = "Printer A";
    result.filament_presets = {"PLA"};
    result.model_hash       = 1;
    return result;
}

} // namespace

TEST_CASE("Slices are compared with the previous one of the same plate", "[PrintTime]")
{
    PrintTime::SliceHistory history;

    SECTION("a first slice has nothing to compare with") {
        history.record(0, snapshot(8100.));
        CHECK_FALSE(history.delta(0).has_value());
        REQUIRE(history.last(0) != nullptr);
        CHECK(history.last(0)->total_seconds == 8100.);
    }
    SECTION("an unknown plate has no slice") {
        CHECK_FALSE(history.delta(3).has_value());
        CHECK(history.last(3) == nullptr);
    }
    SECTION("the second slice reports the difference") {
        history.record(0, snapshot(8100.));
        PrintTime::SliceSnapshot next = snapshot(9300.);
        next.filament_grams           = 12.;
        next.cost                     = 0.30;
        history.record(0, next);

        const std::optional<PrintTime::SliceDelta> delta = history.delta(0);
        REQUIRE(delta.has_value());
        CHECK_THAT(delta->seconds, Catch::Matchers::WithinAbs(1200., 1e-9));
        CHECK_THAT(delta->filament_grams, Catch::Matchers::WithinAbs(2., 1e-9));
        CHECK_THAT(delta->cost, Catch::Matchers::WithinAbs(0.05, 1e-9));
        CHECK(delta->changed_keys.empty());
        CHECK_FALSE(delta->model_changed);
        CHECK_FALSE(delta->printer_changed);
        CHECK_FALSE(delta->filament_changed);
    }
    SECTION("the third slice is compared with the second") {
        history.record(0, snapshot(8100.));
        history.record(0, snapshot(9300.));
        history.record(0, snapshot(9000.));
        REQUIRE(history.delta(0).has_value());
        CHECK_THAT(history.delta(0)->seconds, Catch::Matchers::WithinAbs(-300., 1e-9));
    }
    SECTION("plates do not affect each other") {
        history.record(0, snapshot(8100.));
        history.record(1, snapshot(9300.));
        CHECK_FALSE(history.delta(0).has_value());
        CHECK_FALSE(history.delta(1).has_value());
    }
    SECTION("a forgotten plate starts again") {
        history.record(0, snapshot(8100.));
        history.record(0, snapshot(9300.));
        history.record(1, snapshot(5000.));
        history.forget(0);
        CHECK(history.last(0) == nullptr);
        CHECK_FALSE(history.delta(0).has_value());
        CHECK(history.last(1) != nullptr);
        history.clear();
        CHECK(history.last(1) == nullptr);
    }
}

TEST_CASE("A slice comparison names what changed", "[PrintTime]")
{
    const PrintTime::SliceSnapshot previous = snapshot(8100.);
    PrintTime::SliceSnapshot       current  = snapshot(9300.);

    SECTION("a process setting") {
        current.config.set_deserialize_strict("wall_loops", "7");
        CHECK(PrintTime::compare(previous, current).changed_keys == t_config_option_keys{"wall_loops"});
    }
    SECTION("a setting of the same filament") {
        current.config.set_deserialize_strict("filament_max_volumetric_speed", "3");
        const PrintTime::SliceDelta delta = PrintTime::compare(previous, current);
        CHECK(delta.filament_changed);
        CHECK_FALSE(delta.printer_changed);
        CHECK(delta.changed_keys.empty());
    }
    SECTION("a setting of the same printer") {
        current.config.set_deserialize_strict("machine_max_speed_x", "77,77");
        const PrintTime::SliceDelta delta = PrintTime::compare(previous, current);
        CHECK(delta.printer_changed);
        CHECK_FALSE(delta.filament_changed);
        CHECK(delta.changed_keys.empty());
    }
    SECTION("the filament, without its settings") {
        current.filament_presets = {"PETG"};
        current.config.set_deserialize_strict("nozzle_temperature", "250");
        const PrintTime::SliceDelta delta = PrintTime::compare(previous, current);
        CHECK(delta.filament_changed);
        CHECK(delta.changed_keys.empty());
    }
    SECTION("the printer") {
        current.printer_preset = "Printer B";
        current.config.set_deserialize_strict("compatible_printers", "\"Printer B\"");
        const PrintTime::SliceDelta delta = PrintTime::compare(previous, current);
        CHECK(delta.printer_changed);
        CHECK(delta.changed_keys.empty());
    }
    SECTION("the model") {
        current.model_hash = 2;
        CHECK(PrintTime::compare(previous, current).model_changed);
    }
}

TEST_CASE("A plate shows the most relevant state", "[PrintTime]")
{
    using PrintTime::PlateState;

    const bool slicing      = GENERATE(false, true);
    const bool valid        = GENERATE(false, true);
    const bool failed       = GENERATE(false, true);
    const bool has_previous = GENERATE(false, true);
    CAPTURE(slicing, valid, failed, has_previous);

    const PlateState state = PrintTime::resolve_plate_state(slicing, valid, failed, has_previous);
    if (slicing)
        CHECK(state == PlateState::Slicing);
    else if (valid)
        CHECK(state == PlateState::Ready);
    else if (failed)
        CHECK(state == PlateState::Failed);
    else if (has_previous)
        CHECK(state == PlateState::Stale);
    else
        CHECK(state == PlateState::NotSliced);
}

TEST_CASE("A typed start time is read as a time of day", "[PrintTime]")
{
    struct Case { const char* text; std::optional<int> minute; };
    const Case c = GENERATE(Case{"08:30", 510}, Case{"8:30", 510}, Case{" 8.30 ", 510}, Case{"0830", 510}, Case{"830", 510},
                            Case{"8", 480}, Case{"22", 1320}, Case{"0:00", 0}, Case{"23:59", 1439}, Case{"24:00", std::nullopt},
                            Case{"12:60", std::nullopt}, Case{"2460", std::nullopt}, Case{"25", std::nullopt}, Case{"8:3", std::nullopt},
                            Case{"8:300", std::nullopt}, Case{"-8:30", std::nullopt}, Case{"12345", std::nullopt}, Case{"noon", std::nullopt},
                            Case{":30", std::nullopt}, Case{"8:", std::nullopt}, Case{"", std::nullopt});
    CAPTURE(c.text);
    CHECK(PrintTime::parse_minute_of_day(c.text) == c.minute);
}

TEST_CASE("All plates together show the state that needs attention first", "[PrintTime]")
{
    using PrintTime::PlateState;
    struct Case { std::vector<PlateState> plates; PlateState combined; };
    const Case c = GENERATE(Case{{}, PlateState::NotSliced},
                            Case{{PlateState::Ready, PlateState::Ready}, PlateState::Ready},
                            Case{{PlateState::Ready, PlateState::NotSliced}, PlateState::NotSliced},
                            Case{{PlateState::NotSliced, PlateState::Stale, PlateState::Ready}, PlateState::Stale},
                            Case{{PlateState::Stale, PlateState::Failed}, PlateState::Failed},
                            Case{{PlateState::Failed, PlateState::Slicing, PlateState::Ready}, PlateState::Slicing});
    CHECK(PrintTime::combine_plate_states(c.plates) == c.combined);
}
