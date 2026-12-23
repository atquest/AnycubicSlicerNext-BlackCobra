#pragma once

#include <ctime>
#include <optional>

namespace Slic3r::PrintTime {

// A print duration as it is shown to the user, in whole minutes.
struct Duration
{
    int days{0};
    int hours{0};
    int minutes{0};
};

// Rounds to the nearest minute. Any print shorter than a minute counts as one minute.
Duration round_to_minutes(double seconds);

struct FinishInput
{
    std::time_t           now{0};
    std::optional<int>    start_minute_of_day; // local time, 0..1439; empty starts now
    double                print_seconds{0.};
    std::optional<double> warmup_seconds;      // empty when the printer's warm-up time is not known
};

struct FinishTime
{
    std::time_t start{0};
    std::time_t finish{0};
    int         start_day_offset{0}; // calendar days after today, in local time
    int         finish_day_offset{0};
    bool        excludes_warmup{false};
};

FinishTime compute_finish(const FinishInput& input);

} // namespace Slic3r::PrintTime
