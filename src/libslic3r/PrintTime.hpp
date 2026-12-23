#pragma once

#include "Config.hpp"
#include "PrintConfig.hpp"

#include <cstddef>
#include <ctime>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace Slic3r {

class Print;

} // namespace Slic3r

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

// Reads a typed time of day: "8:30", "8.30", "0830" or "8". Empty when it is not a valid time.
std::optional<int> parse_minute_of_day(const std::string& text);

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

// What a finished slice looked like, kept to explain the next one.
struct SliceSnapshot
{
    double                   total_seconds{0.};
    double                   filament_grams{0.};
    double                   cost{0.};
    DynamicPrintConfig       config;
    std::string              printer_preset;
    std::vector<std::string> filament_presets;
    std::size_t              model_hash{0};
};

struct SliceDelta
{
    double               seconds{0.};
    double               filament_grams{0.};
    double               cost{0.};
    bool                 model_changed{false};
    bool                 printer_changed{false};  // another preset, or a setting of the preset
    bool                 filament_changed{false}; // likewise
    t_config_option_keys changed_keys; // process settings only
};

// Describes a print that has been sliced. The statistics are filled in by the G-code export.
SliceSnapshot take_snapshot(const Print& print, double total_seconds);

SliceDelta compare(const SliceSnapshot& previous, const SliceSnapshot& current);

// The last two slices of each plate, for this session. Main thread only.
class SliceHistory
{
public:
    void                      record(int print_index, SliceSnapshot snapshot);
    std::optional<SliceDelta> delta(int print_index) const; // empty until a plate has two slices
    const SliceSnapshot*      last(int print_index) const;
    void                      forget(int print_index);
    void                      clear();

private:
    struct Entry
    {
        std::optional<SliceSnapshot> previous;
        SliceSnapshot                current;
    };
    std::map<int, Entry> m_plates;
};

enum class PlateState { NotSliced, Slicing, Ready, Stale, Failed };

// Stale: sliced before, but the settings or the model changed since.
PlateState resolve_plate_state(bool slicing, bool valid, bool failed, bool has_previous);

// One state for several plates: the one that needs attention first. Ready only when all plates are.
PlateState combine_plate_states(const std::vector<PlateState>& states);

} // namespace Slic3r::PrintTime
