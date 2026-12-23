#include "PrintTime.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace Slic3r::PrintTime {

namespace {

constexpr long long MINUTES_PER_HOUR = 60;
constexpr long long MINUTES_PER_DAY  = 24 * MINUTES_PER_HOUR;

long long whole_minutes(double seconds)
{
    if (!(seconds > 0.))
        return 0;
    return std::max(1LL, std::llround(seconds / 60.));
}

std::tm to_local(std::time_t time)
{
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &time);
#else
    localtime_r(&time, &tm);
#endif
    return tm;
}

// Days between two local calendar dates. Compares dates rather than elapsed time, so that a
// day with a daylight saving change still counts as one.
int calendar_days_between(std::time_t from, std::time_t to)
{
    const auto day_number = [](std::time_t time) {
        const std::tm tm = to_local(time);
        // Counting from March puts the leap day at the end of the year.
        const int year        = tm.tm_year + 1900 - (tm.tm_mon < 2 ? 1 : 0);
        const int month       = (tm.tm_mon + 10) % 12;
        const int day_of_year = (153 * month + 2) / 5 + tm.tm_mday - 1;
        return 365 * year + year / 4 - year / 100 + year / 400 + day_of_year;
    };
    return day_number(to) - day_number(from);
}

std::time_t start_time(std::time_t now, int minute_of_day)
{
    std::tm   tm             = to_local(now);
    const int current_minute = tm.tm_hour * 60 + tm.tm_min;
    if (minute_of_day < current_minute)
        ++tm.tm_mday;
    tm.tm_hour  = minute_of_day / 60;
    tm.tm_min   = minute_of_day % 60;
    tm.tm_sec   = 0;
    tm.tm_isdst = -1;
    return std::mktime(&tm);
}

} // namespace

Duration round_to_minutes(double seconds)
{
    const long long minutes = whole_minutes(seconds);
    Duration        duration;
    duration.days    = int(minutes / MINUTES_PER_DAY);
    duration.hours   = int(minutes % MINUTES_PER_DAY / MINUTES_PER_HOUR);
    duration.minutes = int(minutes % MINUTES_PER_HOUR);
    return duration;
}

FinishTime compute_finish(const FinishInput& input)
{
    FinishTime result;
    result.start = input.start_minute_of_day ? start_time(input.now, *input.start_minute_of_day) : input.now;
    // Rounded like the duration on screen, so that start, duration and finish add up there.
    const long long minutes  = whole_minutes(input.print_seconds) + whole_minutes(input.warmup_seconds.value_or(0.));
    result.finish            = result.start + std::time_t(minutes * 60);
    result.start_day_offset  = calendar_days_between(input.now, result.start);
    result.finish_day_offset = calendar_days_between(input.now, result.finish);
    result.excludes_warmup   = !input.warmup_seconds.has_value();
    return result;
}

} // namespace Slic3r::PrintTime
