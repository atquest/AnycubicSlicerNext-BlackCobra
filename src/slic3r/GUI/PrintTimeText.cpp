#include "PrintTimeText.hpp"

#include "I18N.hpp"
#include "format.hpp"
#include "libslic3r/Config.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/PrintTime.hpp"

#include <wx/datetime.h>
#include <wx/string.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <ctime>
#include <string>
#include <vector>

namespace Slic3r::GUI {

namespace {

std::string date_time_text(std::time_t time, const char* pattern) { return wxDateTime(time).Format(pattern).ToUTF8().data(); }

std::string two_digits(int value) { return value < 10 ? "0" + std::to_string(value) : std::to_string(value); }

std::string setting_name(const t_config_option_key& key)
{
    const ConfigOptionDef* def = print_config_def.get(key);
    if (def == nullptr)
        return key;
    const std::string& label = def->full_label.empty() ? def->label : def->full_label;
    return label.empty() ? key : _u8L(label);
}

} // namespace

std::string duration_text(double seconds)
{
    const PrintTime::Duration duration = PrintTime::round_to_minutes(seconds);
    if (duration.days > 0)
        // TRN A print duration in days, hours and minutes, for example "1 d 4 h 05 min".
        return format(_u8L("%1% d %2% h %3% min"), duration.days, duration.hours, two_digits(duration.minutes));
    if (duration.hours > 0)
        // TRN A print duration in hours and minutes, for example "2 h 05 min".
        return format(_u8L("%1% h %2% min"), duration.hours, two_digits(duration.minutes));
    // TRN A print duration in minutes.
    return format(_u8L("%1% min"), duration.minutes);
}

std::string exact_duration_text(double seconds)
{
    if (seconds > 0. && seconds < 1.)
        // TRN A duration of less than a second.
        return _u8L("<1 s");
    const long whole = std::lround(seconds);
    if (whole >= 3600)
        return duration_text(seconds);
    if (whole >= 60)
        // TRN A duration in minutes and seconds, for example "53 min 09 s".
        return format(_u8L("%1% min %2% s"), whole / 60, two_digits(int(whole % 60)));
    // TRN A duration in seconds.
    return format(_u8L("%1% s"), whole);
}

std::string clock_text(std::time_t time) { return date_time_text(time, "%H:%M"); }

std::string finish_text(const PrintTime::FinishTime& finish)
{
    const std::string clock = clock_text(finish.finish);
    if (finish.finish_day_offset <= 0)
        // TRN When a print will be finished. %1% is a time of day.
        return format(_u8L("done at %1%"), clock);
    if (finish.finish_day_offset == 1)
        // TRN When a print will be finished. %1% is a time of day.
        return format(_u8L("done tomorrow at %1%"), clock);
    // TRN When a print will be finished. %1% is a short date such as "Fri 25 Dec", %2% a time of day.
    return format(_u8L("done on %1% at %2%"), date_time_text(finish.finish, "%a %d %b"), clock);
}

std::string remaining_text(double seconds, bool short_text)
{
    if (seconds < PrintTime::MIN_REMAINING_SECONDS)
        // TRN Shown instead of the time left, at the last layers of a print.
        return _u8L_CONTEXT("done", "Time left");
    if (short_text && PrintTime::round_to_minutes(seconds).days > 0) {
        const PrintTime::Duration duration = PrintTime::round_to_minutes(std::round(seconds / 3600.) * 3600.);
        // TRN Time until the print is finished, in days and hours, for example "1 d 4 h left".
        return format(_u8L("%1% d %2% h left"), duration.days, duration.hours);
    }
    // TRN Time until the print is finished. %1% is a duration, for example "2 h 05 min".
    return format(_u8L("%1% left"), duration_text(seconds));
}

std::string delta_text(double seconds)
{
    if (std::abs(seconds) < SAME_TIME_SECONDS)
        return _u8L("About the same time as the previous slice");
    const std::string difference = duration_text(std::abs(seconds));
    // TRN %1% is a duration, for example "12 min".
    return seconds > 0. ? format(_u8L("%1% longer than the previous slice"), difference) :
                          // TRN %1% is a duration, for example "12 min".
                          format(_u8L("%1% shorter than the previous slice"), difference);
}

std::string changes_text(const PrintTime::SliceDelta& delta)
{
    std::vector<std::string> names;
    if (delta.model_changed)
        names.emplace_back(_u8L("Model"));
    if (delta.printer_changed)
        names.emplace_back(_u8L("Printer"));
    if (delta.filament_changed)
        names.emplace_back(_u8L("Filament"));
    for (const t_config_option_key& key : delta.changed_keys)
        names.emplace_back(setting_name(key));
    if (names.empty())
        return {};

    constexpr std::size_t max_names = 3;
    const std::size_t     shown     = std::min(names.size(), max_names);
    std::string           list      = names.front();
    for (std::size_t i = 1; i < shown; ++i)
        list += ", " + names[i];
    if (names.size() == shown)
        // TRN %1% is a list of what changed since the previous slice, for example "Layer height, Wall loops".
        return format(_u8L("Changed: %1%"), list);
    const int more = int(names.size() - shown);
    // TRN %1% is a list of setting names, %2% the number of changed settings that are not in the list.
    return format(_L_PLURAL("Changed: %1% and %2% more", "Changed: %1% and %2% more", more), list, more);
}

} // namespace Slic3r::GUI
