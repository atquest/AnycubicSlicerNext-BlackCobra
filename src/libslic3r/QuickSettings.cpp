#include "QuickSettings.hpp"

#include "Config.hpp"
#include "Preset.hpp"
#include "PrintConfig.hpp"

#include <boost/algorithm/string/classification.hpp>
#include <boost/algorithm/string/join.hpp>
#include <boost/algorithm/string/split.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Slic3r::QuickSettings {

namespace {

constexpr const char* LAYER_HEIGHT = "layer_height";
constexpr const char* WALLS        = "wall_loops";
constexpr const char* INFILL       = "sparse_infill_density";

struct NozzleGoals
{
    double                  nozzle_diameter;
    std::vector<GoalValues> goals;
};

// The wall counts give about the same wall thickness for every nozzle.
const std::vector<NozzleGoals>& goal_table()
{
    static const std::vector<NozzleGoals> table{
        {0.25, {{Goal::Draft, 0.14, 4, 10}, {Goal::Standard, 0.10, 4, 15}, {Goal::Strong, 0.10, 6, 30}, {Goal::Fine, 0.06, 5, 15}}},
        {0.4, {{Goal::Draft, 0.28, 2, 10}, {Goal::Standard, 0.20, 2, 15}, {Goal::Strong, 0.20, 4, 30}, {Goal::Fine, 0.12, 3, 15}}},
        {0.6, {{Goal::Draft, 0.42, 2, 10}, {Goal::Standard, 0.30, 2, 15}, {Goal::Strong, 0.30, 3, 30}, {Goal::Fine, 0.18, 2, 15}}},
        {0.8, {{Goal::Draft, 0.56, 2, 10}, {Goal::Standard, 0.40, 2, 15}, {Goal::Strong, 0.40, 3, 30}, {Goal::Fine, 0.24, 2, 15}}},
    };
    return table;
}

bool same_length(double a, double b) { return std::abs(a - b) < 1e-4; }

bool contains_key(const std::vector<std::string>& keys, const std::string& key)
{
    return std::find(keys.begin(), keys.end(), key) != keys.end();
}

} // namespace

std::vector<GoalValues> goals_for_nozzle(double nozzle_diameter)
{
    for (const NozzleGoals& row : goal_table())
        if (same_length(row.nozzle_diameter, nozzle_diameter))
            return row.goals;
    return {};
}

std::string find_profile(const std::vector<Profile>& profiles, double layer_height, const std::string& default_profile)
{
    const Profile* found       = nullptr;
    const auto     is_standard = [](const Profile& profile) { return profile.name.find("Standard") != std::string::npos; };
    for (const Profile& profile : profiles) {
        if (!same_length(profile.layer_height, layer_height))
            continue;
        if (profile.name == default_profile)
            return profile.name;
        if (found == nullptr || (is_standard(profile) && !is_standard(*found)))
            found = &profile;
    }
    return found == nullptr ? std::string() : found->name;
}

std::vector<std::pair<std::string, std::string>> goal_changes(const DynamicPrintConfig& config, const GoalValues& values)
{
    std::vector<std::pair<std::string, std::string>> changes;
    const auto* layer_height = config.option<ConfigOptionFloat>(LAYER_HEIGHT);
    if (layer_height == nullptr || !same_length(layer_height->value, values.layer_height))
        changes.emplace_back(LAYER_HEIGHT, ConfigOptionFloat(values.layer_height).serialize());
    const auto* walls = config.option<ConfigOptionInt>(WALLS);
    if (walls == nullptr || walls->value != values.wall_loops)
        changes.emplace_back(WALLS, ConfigOptionInt(values.wall_loops).serialize());
    const auto* infill = config.option<ConfigOptionPercent>(INFILL);
    if (infill == nullptr || infill->value != values.infill_percent)
        changes.emplace_back(INFILL, ConfigOptionPercent(values.infill_percent).serialize());
    return changes;
}

std::optional<Goal> active_goal(const DynamicPrintConfig& config, const std::vector<GoalValues>& goals)
{
    for (const GoalValues& values : goals)
        if (goal_changes(config, values).empty())
            return values.goal;
    return std::nullopt;
}

bool only_goal_changes(const std::vector<std::string>& changed_keys, const DynamicPrintConfig& config, const std::vector<GoalValues>& goals)
{
    return std::all_of(changed_keys.begin(), changed_keys.end(),
                       [](const std::string& key) { return key == WALLS || key == INFILL; }) &&
           active_goal(config, goals).has_value();
}

const std::vector<std::string>& fixed_keys()
{
    static const std::vector<std::string> keys{LAYER_HEIGHT, WALLS,       "sparse_infill_pattern", INFILL,        "enable_support",
                                               "support_type", "brim_type", "brim_width",            "ironing_type",
                                               "zaa_enabled",  "brick_layers"};
    return keys;
}

PinnedSettings PinnedSettings::parse(const std::string& text)
{
    std::vector<std::string> keys;
    boost::split(keys, text, boost::is_any_of(";"));
    PinnedSettings pins;
    for (const std::string& key : keys)
        if (can_pin(key) && !pins.contains(key))
            pins.m_keys.push_back(key);
    return pins;
}

std::string PinnedSettings::serialize() const { return boost::join(m_keys, ";"); }

bool PinnedSettings::can_pin(const std::string& key)
{
    return contains_key(Preset::print_options(), key) && !contains_key(fixed_keys(), key);
}

bool PinnedSettings::contains(const std::string& key) const { return contains_key(m_keys, key); }

bool PinnedSettings::toggle(const std::string& key)
{
    const auto it = std::find(m_keys.begin(), m_keys.end(), key);
    if (it != m_keys.end()) {
        m_keys.erase(it);
        return false;
    }
    if (!can_pin(key))
        return false;
    m_keys.push_back(key);
    return true;
}

std::vector<SettingGroup> group_settings(const std::vector<std::string>& keys, const std::function<std::string(const std::string&)>& title_of)
{
    std::vector<SettingGroup> groups;
    for (const std::string& key : keys) {
        const std::string title = title_of(key);
        auto              group = std::find_if(groups.begin(), groups.end(), [&title](const SettingGroup& other) { return other.title == title; });
        if (group == groups.end())
            group = groups.insert(groups.end(), SettingGroup{title, {}});
        group->keys.push_back(key);
    }
    return groups;
}

std::vector<std::string> changed_keys(const DynamicPrintConfig& config, const DynamicPrintConfig& earlier, const std::vector<std::string>& keys)
{
    std::vector<std::string> changed;
    for (const std::string& key : keys) {
        const ConfigOption* now    = config.option(key);
        const ConfigOption* before = earlier.option(key);
        if (now != nullptr && before != nullptr && *now != *before)
            changed.push_back(key);
    }
    return changed;
}

} // namespace Slic3r::QuickSettings
