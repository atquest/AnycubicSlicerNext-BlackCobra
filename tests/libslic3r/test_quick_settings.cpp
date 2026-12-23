#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "libslic3r/Config.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/QuickSettings.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace Slic3r;
using namespace Slic3r::QuickSettings;

namespace {

DynamicPrintConfig process(double layer_height, int walls, int infill)
{
    DynamicPrintConfig config;
    config.set_key_value("layer_height", new ConfigOptionFloat(layer_height));
    config.set_key_value("wall_loops", new ConfigOptionInt(walls));
    config.set_key_value("sparse_infill_density", new ConfigOptionPercent(infill));
    return config;
}

GoalValues goal_of(double nozzle, Goal goal)
{
    const std::vector<GoalValues> goals = goals_for_nozzle(nozzle);
    const auto it = std::find_if(goals.begin(), goals.end(), [goal](const GoalValues& values) { return values.goal == goal; });
    REQUIRE(it != goals.end());
    return *it;
}

void check_goal(double nozzle, Goal goal, double layer_height, int walls, int infill)
{
    const GoalValues values = goal_of(nozzle, goal);
    CHECK_THAT(values.layer_height, Catch::Matchers::WithinAbs(layer_height, 1e-9));
    CHECK(values.wall_loops == walls);
    CHECK(values.infill_percent == infill);
}

} // namespace

TEST_CASE("Goals of a 0.4 nozzle", "[QuickSettings]")
{
    check_goal(0.4, Goal::Draft, 0.28, 2, 10);
    check_goal(0.4, Goal::Standard, 0.20, 2, 15);
    check_goal(0.4, Goal::Strong, 0.20, 4, 30);
    check_goal(0.4, Goal::Fine, 0.12, 3, 15);
}

TEST_CASE("Every known nozzle has all goals, in the order they are shown", "[QuickSettings]")
{
    const double nozzle = GENERATE(0.25, 0.4, 0.6, 0.8);
    CAPTURE(nozzle);
    const std::vector<GoalValues> goals = goals_for_nozzle(nozzle);
    REQUIRE(goals.size() == 4);
    CHECK(goals[0].goal == Goal::Draft);
    CHECK(goals[1].goal == Goal::Standard);
    CHECK(goals[2].goal == Goal::Strong);
    CHECK(goals[3].goal == Goal::Fine);
    CHECK(goals[0].layer_height > goals[1].layer_height);
    CHECK(goals[2].layer_height == goals[1].layer_height);
    CHECK(goals[3].layer_height < goals[1].layer_height);
    CHECK(goals[2].wall_loops > goals[1].wall_loops);
}

TEST_CASE("A nozzle without a table has no goals", "[QuickSettings]")
{
    CHECK(goals_for_nozzle(0.5).empty());
    CHECK(goals_for_nozzle(0.).empty());
    CHECK(goals_for_nozzle(0.4 + 1e-7).size() == 4); // read from a file as a rounded number
}

TEST_CASE("The profile of a goal is the one with its layer height", "[QuickSettings]")
{
    const std::vector<Profile> profiles{{"0.20mm High Quality @P", 0.2}, {"0.20mm Standard @P", 0.2}, {"0.28mm Standard @P", 0.28}};

    CHECK(find_profile(profiles, 0.28, "") == "0.28mm Standard @P");
    CHECK(find_profile(profiles, 0.12, "").empty());
    SECTION("the printer's default wins")
    {
        CHECK(find_profile(profiles, 0.2, "0.20mm Standard @P") == "0.20mm Standard @P");
        CHECK(find_profile(profiles, 0.2, "0.20mm High Quality @P") == "0.20mm High Quality @P");
    }
    SECTION("without a default of that height a standard profile wins")
    {
        CHECK(find_profile(profiles, 0.2, "0.28mm Standard @P") == "0.20mm Standard @P");
    }
    SECTION("otherwise the first one")
    {
        CHECK(find_profile({{"0.20mm Speed @P", 0.2}, {"0.20mm Quality @P", 0.2}}, 0.2, "") == "0.20mm Speed @P");
    }
}

TEST_CASE("A goal is active when its three values are set", "[QuickSettings]")
{
    const std::vector<GoalValues> goals = goals_for_nozzle(0.4);
    CHECK(active_goal(process(0.2, 2, 15), goals) == Goal::Standard);
    CHECK(active_goal(process(0.2, 4, 30), goals) == Goal::Strong);
    CHECK(active_goal(process(0.2, 4, 15), goals) == std::nullopt);
    CHECK(active_goal(process(0.16, 2, 15), goals) == std::nullopt);
    CHECK(active_goal(DynamicPrintConfig(), goals) == std::nullopt);
}

TEST_CASE("A goal only writes the values that differ", "[QuickSettings]")
{
    using Changes = std::vector<std::pair<std::string, std::string>>;
    const GoalValues strong = goal_of(0.4, Goal::Strong);
    CHECK(goal_changes(process(0.2, 2, 15), strong) == Changes{{"wall_loops", "4"}, {"sparse_infill_density", "30%"}});
    CHECK(goal_changes(process(0.2, 4, 30), strong).empty());
    CHECK(goal_changes(process(0.28, 4, 30), strong) == Changes{{"layer_height", "0.2"}});
}

TEST_CASE("Walls and infill set by a goal are not the user's own changes", "[QuickSettings]")
{
    const std::vector<GoalValues> goals = goals_for_nozzle(0.4);
    CHECK(only_goal_changes({"wall_loops", "sparse_infill_density"}, process(0.2, 4, 30), goals));
    CHECK(only_goal_changes({}, process(0.2, 2, 15), goals));
    CHECK_FALSE(only_goal_changes({"wall_loops"}, process(0.2, 5, 30), goals));
    CHECK_FALSE(only_goal_changes({"wall_loops", "enable_support"}, process(0.2, 4, 30), goals));
    CHECK_FALSE(only_goal_changes({"layer_height"}, process(0.2, 2, 15), goals));
}

TEST_CASE("Pinned settings survive being stored", "[QuickSettings]")
{
    PinnedSettings pins;
    CHECK(pins.toggle("seam_position"));
    CHECK(pins.toggle("top_shell_layers"));
    CHECK(pins.contains("seam_position"));
    CHECK(PinnedSettings::parse(pins.serialize()).keys() == std::vector<std::string>{"seam_position", "top_shell_layers"});

    CHECK_FALSE(pins.toggle("seam_position"));
    CHECK_FALSE(pins.contains("seam_position"));
    CHECK(pins.serialize() == "top_shell_layers");
}

TEST_CASE("Unusable stored pins are dropped", "[QuickSettings]")
{
    CHECK(PinnedSettings::parse("").keys().empty());
    // Unknown, not a process setting, twice, and always shown.
    CHECK(PinnedSettings::parse(";no_such_key;nozzle_temperature;seam_position;seam_position;layer_height;").keys() ==
          std::vector<std::string>{"seam_position"});
}

TEST_CASE("Only process settings that are not always shown can be pinned", "[QuickSettings]")
{
    CHECK(PinnedSettings::can_pin("seam_position"));
    CHECK_FALSE(PinnedSettings::can_pin("wall_loops"));
    CHECK_FALSE(PinnedSettings::can_pin("nozzle_temperature"));
    CHECK_FALSE(PinnedSettings::can_pin("no_such_key"));
    PinnedSettings pins;
    CHECK_FALSE(pins.toggle("wall_loops"));
    CHECK(pins.keys().empty());
}

TEST_CASE("Pinned settings of one group are kept together", "[QuickSettings]")
{
    const auto title_of = [](const std::string& key) -> std::string {
        if (key == "line_width" || key == "initial_layer_line_width")
            return "Line width";
        return key == "outer_wall_speed" ? "Other layers speed" : "";
    };
    const std::vector<SettingGroup> groups = group_settings({"line_width", "outer_wall_speed", "initial_layer_line_width", "notes"}, title_of);
    REQUIRE(groups.size() == 3);
    CHECK(groups[0].title == "Line width");
    CHECK(groups[0].keys == std::vector<std::string>{"line_width", "initial_layer_line_width"});
    CHECK(groups[1].title == "Other layers speed");
    CHECK(groups[1].keys == std::vector<std::string>{"outer_wall_speed"});
    CHECK(groups[2].title.empty());
    CHECK(groups[2].keys == std::vector<std::string>{"notes"});
    CHECK(group_settings({}, title_of).empty());
}

TEST_CASE("The changed settings are those that differ from an earlier config", "[QuickSettings]")
{
    const DynamicPrintConfig before = process(0.24, 2, 15);
    const std::vector<std::string> keys{"layer_height", "wall_loops", "enable_support"};
    CHECK(changed_keys(process(0.2, 2, 15), before, keys) == std::vector<std::string>{"layer_height"});
    CHECK(changed_keys(before, before, keys).empty());
}
