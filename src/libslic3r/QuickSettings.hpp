#pragma once

#include "PrintConfig.hpp"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Slic3r::QuickSettings {

// What a print is for. Shown in this order.
enum class Goal { Draft, Standard, Strong, Fine };

// The values a goal stands for. Everything else, speeds and line widths included, comes from the profile.
struct GoalValues
{
    Goal   goal{Goal::Standard};
    double layer_height{0.};
    int    wall_loops{0};
    int    infill_percent{0};
};

// Empty for a nozzle size without a table of its own.
std::vector<GoalValues> goals_for_nozzle(double nozzle_diameter);

struct Profile
{
    std::string name;
    double      layer_height{0.};
};

// The profile with this layer height. Of several, the printer's default one, else a "Standard" one, else the first.
// Empty when there is none.
std::string find_profile(const std::vector<Profile>& profiles, double layer_height, const std::string& default_profile);

// The goal whose three values are all set.
std::optional<Goal> active_goal(const DynamicPrintConfig& config, const std::vector<GoalValues>& goals);

// Key and serialized value of what has to change in this config to reach the goal.
std::vector<std::pair<std::string, std::string>> goal_changes(const DynamicPrintConfig& config, const GoalValues& values);

// True when the changes to a profile are no more than the walls and infill that a goal has set.
bool only_goal_changes(const std::vector<std::string>& changed_keys, const DynamicPrintConfig& config, const std::vector<GoalValues>& goals);

// The process settings the user added to the ones that are always in the quick view, in the order they were added.
class PinnedSettings
{
public:
    static PinnedSettings parse(const std::string& text);
    std::string           serialize() const;

    static bool can_pin(const std::string& key);

    bool                            contains(const std::string& key) const;
    bool                            toggle(const std::string& key); // returns whether the setting is pinned now
    const std::vector<std::string>& keys() const { return m_keys; }

private:
    std::vector<std::string> m_keys;
};

// The settings of the quick view that are not pinned but always there.
const std::vector<std::string>& fixed_keys();

struct SettingGroup
{
    std::string              title;
    std::vector<std::string> keys;
};

// The keys by the title that `title_of` gives them. Groups and keys keep the order in which they first appear.
std::vector<SettingGroup> group_settings(const std::vector<std::string>& keys, const std::function<std::string(const std::string&)>& title_of);

// Which of these keys have another value than in an earlier config. A key that one of them lacks is not a change.
std::vector<std::string> changed_keys(const DynamicPrintConfig& config, const DynamicPrintConfig& earlier, const std::vector<std::string>& keys);

} // namespace Slic3r::QuickSettings
