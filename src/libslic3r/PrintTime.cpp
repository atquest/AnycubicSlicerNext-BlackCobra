#include "PrintTime.hpp"

#include "Config.hpp"
#include "Model.hpp"
#include "Point.hpp"
#include "Preset.hpp"
#include "Print.hpp"
#include "PrintConfig.hpp"
#include "TriangleMesh.hpp"

#include <Eigen/Core>
#include <boost/container_hash/hash.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <optional>
#include <regex>
#include <set>
#include <string>
#include <utility>
#include <vector>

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

void hash_matrix(std::size_t& seed, const Transform3d& matrix)
{
    for (Eigen::Index i = 0; i < matrix.matrix().size(); ++i)
        boost::hash_combine(seed, matrix.matrix().data()[i]);
}

// Shapes, sizes and placement of everything on the plate. Not a content hash: two meshes with
// the same number of triangles and the same volume count as equal.
std::size_t hash_model(const Print& print)
{
    std::size_t seed = 0;
    for (const PrintObject* object : print.objects()) {
        for (const ModelVolume* volume : object->model_object()->volumes) {
            boost::hash_combine(seed, int(volume->type()));
            boost::hash_combine(seed, volume->mesh().facets_count());
            boost::hash_combine(seed, volume->mesh().stats().volume);
            hash_matrix(seed, volume->get_matrix());
        }
        for (const PrintInstance& instance : object->instances())
            hash_matrix(seed, instance.model_instance->get_matrix());
    }
    return seed;
}

// Options that describe a preset or the output file, not the print itself.
bool is_bookkeeping(const t_config_option_key& key)
{
    static const std::set<std::string> keys{"compatible_printers",
                                            "compatible_printers_condition",
                                            "compatible_prints",
                                            "compatible_prints_condition",
                                            "inherits",
                                            "notes",
                                            "filename_format",
                                            "print_extruder_id",
                                            "print_extruder_variant"};
    return keys.count(key) > 0;
}

std::set<std::string> to_set(const std::vector<std::string>& keys) { return {keys.begin(), keys.end()}; }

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

std::optional<int> parse_minute_of_day(const std::string& text)
{
    static const std::regex with_separator("\\s*(\\d{1,2})[:.](\\d{2})\\s*");
    static const std::regex digits_only("\\s*(\\d{1,2})(\\d{2})?\\s*");

    std::smatch match;
    if (!std::regex_match(text, match, with_separator) && !std::regex_match(text, match, digits_only))
        return std::nullopt;
    const int hour   = std::stoi(match[1].str());
    const int minute = match[2].matched ? std::stoi(match[2].str()) : 0;
    if (hour > 23 || minute > 59)
        return std::nullopt;
    return hour * 60 + minute;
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

SliceSnapshot take_snapshot(const Print& print, double total_seconds)
{
    SliceSnapshot snapshot;
    snapshot.total_seconds  = total_seconds;
    snapshot.filament_grams = print.print_statistics().total_weight;
    snapshot.cost           = print.print_statistics().total_cost;
    snapshot.config         = print.full_print_config();
    if (const auto* printer = snapshot.config.option<ConfigOptionString>("printer_settings_id"))
        snapshot.printer_preset = printer->value;
    if (const auto* filaments = snapshot.config.option<ConfigOptionStrings>("filament_settings_id"))
        snapshot.filament_presets = filaments->values;
    snapshot.model_hash = hash_model(print);
    return snapshot;
}

SliceDelta compare(const SliceSnapshot& previous, const SliceSnapshot& current)
{
    static const std::set<std::string> process_keys  = to_set(Preset::print_options());
    static const std::set<std::string> filament_keys = to_set(Preset::filament_options());
    static const std::set<std::string> printer_keys  = to_set(Preset::printer_options());

    SliceDelta delta;
    delta.seconds          = current.total_seconds - previous.total_seconds;
    delta.filament_grams   = current.filament_grams - previous.filament_grams;
    delta.cost             = current.cost - previous.cost;
    delta.model_changed    = current.model_hash != previous.model_hash;
    delta.printer_changed  = current.printer_preset != previous.printer_preset;
    delta.filament_changed = current.filament_presets != previous.filament_presets;

    for (const t_config_option_key& key : previous.config.diff(current.config)) {
        if (is_bookkeeping(key))
            continue;
        if (process_keys.count(key) > 0)
            delta.changed_keys.push_back(key);
        else if (filament_keys.count(key) > 0)
            delta.filament_changed = true;
        else if (printer_keys.count(key) > 0)
            delta.printer_changed = true;
    }
    return delta;
}

void SliceHistory::record(int print_index, SliceSnapshot snapshot)
{
    const auto it = m_plates.find(print_index);
    if (it == m_plates.end()) {
        m_plates.emplace(print_index, Entry{std::nullopt, std::move(snapshot)});
        return;
    }
    it->second.previous = std::move(it->second.current);
    it->second.current  = std::move(snapshot);
}

std::optional<SliceDelta> SliceHistory::delta(int print_index) const
{
    const auto it = m_plates.find(print_index);
    if (it == m_plates.end() || !it->second.previous)
        return std::nullopt;
    return compare(*it->second.previous, it->second.current);
}

const SliceSnapshot* SliceHistory::last(int print_index) const
{
    const auto it = m_plates.find(print_index);
    return it == m_plates.end() ? nullptr : &it->second.current;
}

void SliceHistory::forget(int print_index) { m_plates.erase(print_index); }

void SliceHistory::clear() { m_plates.clear(); }

PlateState resolve_plate_state(bool slicing, bool valid, bool failed, bool has_previous)
{
    if (slicing)
        return PlateState::Slicing;
    if (valid)
        return PlateState::Ready;
    if (failed)
        return PlateState::Failed;
    return has_previous ? PlateState::Stale : PlateState::NotSliced;
}

PlateState combine_plate_states(const std::vector<PlateState>& states)
{
    for (PlateState state : {PlateState::Slicing, PlateState::Failed, PlateState::Stale, PlateState::NotSliced})
        if (std::find(states.begin(), states.end(), state) != states.end())
            return state;
    return states.empty() ? PlateState::NotSliced : PlateState::Ready;
}

} // namespace Slic3r::PrintTime
