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

// How the print time is spread over the layers, first layer first.
class LayerTimes
{
public:
    LayerTimes() = default;
    // The total may include time that belongs to no layer. That time counts as spent before the first one.
    LayerTimes(std::vector<float> layer_seconds, double total_seconds);

    bool        empty() const { return m_seconds.empty(); }
    std::size_t size() const { return m_seconds.size(); }
    double      total() const { return m_total; }
    float       layer(std::size_t index) const { return m_seconds[index]; }
    double      remaining_after(std::size_t index) const { return m_remaining[index]; }
    double      elapsed_after(std::size_t index) const { return m_total - m_remaining[index]; }

    // The time to compare layers with: the slowest one. The first layer is left out when there are more,
    // because it prints at its own low speed and would make all others look alike.
    float reference() const { return m_reference; }

    // How slow a layer that takes this long is: 0 up to the median layer time, 1 from three times that time on.
    float slowness(float layer_seconds) const;

    // The time of each layer, or of the slowest layer in each of `rows` parts when there are more layers than rows.
    // The first and the last entry are always the first and the last part of the height.
    std::vector<float> slowest_per_row(std::size_t rows) const;

private:
    std::vector<float>  m_seconds;
    std::vector<double> m_remaining;
    double              m_total{0.};
    float               m_reference{0.f};
    float               m_median{0.f};
};

// When a layer is done. Counts back from the finish time in the whole minutes that are shown as the time left.
std::time_t layer_finish(std::time_t print_finish, double remaining_seconds);

// Time left that is too short to show. The print counts as done.
constexpr double MIN_REMAINING_SECONDS = 30.;

// True when the print goes back down to its first layer, as it does when objects are printed one by one.
bool starts_over(const std::vector<double>& layer_heights);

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
