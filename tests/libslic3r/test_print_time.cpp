#include <catch2/catch_all.hpp>

#include "libslic3r/PrintTime.hpp"

#include <cstdlib>
#include <ctime>
#include <optional>
#include <string>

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
