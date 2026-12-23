#include <catch2/catch_test_macros.hpp>

#include "slic3r/GUI/BitmapCache.hpp"
#include "slic3r/GUI/Widgets/StateColor.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

#include <wx/colour.h>
#include <wx/string.h>

namespace {

struct ThemeGuard
{
    explicit ThemeGuard(bool dark) { StateColor::SetDarkMode(dark); }
    ~ThemeGuard() { StateColor::SetDarkMode(false); }
};

// Relative luminance and contrast ratio as defined by WCAG 2.
double luminance(const wxColour& color)
{
    auto channel = [](unsigned char value) {
        const double v = value / 255.0;
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * channel(color.Red()) + 0.7152 * channel(color.Green()) + 0.0722 * channel(color.Blue());
}

double contrast(const wxColour& a, const wxColour& b)
{
    const double la = luminance(a);
    const double lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

double themed_contrast(const char* text, const char* background)
{
    return contrast(StateColor::darkModeColorFor(wxColour(text)), StateColor::darkModeColorFor(wxColour(background)));
}

struct Pair
{
    const char* text;
    const char* background;
};

// Text and background colors, as the source code names them, that appear together on screen.
const std::vector<Pair> READABLE_PAIRS = {
    {"#262E30", "#FFFFFF"}, // text on a panel
    {"#262E30", "#FFFFFC"}, // text in an input box
    {"#262E30", "#DFDFDF"}, // text on a button
    {"#262E30", "#D4D4D4"}, // text on a hovered button
    {"#262E30", "#F8F8F8"}, // sidebar title
    {"#363636", "#FFFFFF"}, // parameter label
    {"#363636", "#BFE1DE"}, // checked item in a drop-down list
    {"#323A3D", "#FFFFFF"},
    {"#6B6B6B", "#FFFFFF"}, // captions and hints
    {"#6B6B6B", "#FFFFFC"}, // unit in an input box
    {"#6B6B6A", "#FFFFFC"},
    {"#6B6B6B", "#D9D9D9"}, // unselected side of a switch
    {"#009688", "#FFFFFF"}, // links
    {"#FEFEFE", "#009688"}, // text on the accent color
    {"#FEFEFE", "#26A69A"}, // text on the hovered accent color
    {"#F1754E", "#FFFFFF"}, // modified values
    {"#F1754E", "#EEEEEE"}, // modified value, hovered
    {"#F1754E", "#D9D9D9"},
    {"#FF6F00", "#FFFFFF"}, // warnings
    {"#D01B1B", "#FFFFFF"}, // errors
};

} // namespace

TEST_CASE("Text is readable in both themes", "[ThemeColors]")
{
    for (const bool dark : {false, true}) {
        const ThemeGuard theme(dark);
        for (const Pair& pair : READABLE_PAIRS) {
            INFO((dark ? "dark: " : "light: ") << pair.text << " on " << pair.background);
            CHECK(themed_contrast(pair.text, pair.background) >= 4.5);
        }
    }
}

TEST_CASE("The dark theme uses the colors of the design", "[ThemeColors]")
{
    const ThemeGuard theme(true);
    CHECK(StateColor::darkModeColorFor(wxColour("#FFFFFF")) == wxColour("#1F2023"));
    CHECK(StateColor::darkModeColorFor(wxColour("#3B4446")) == wxColour("#111214"));
    CHECK(StateColor::darkModeColorFor(wxColour("#009688")) == wxColour("#ECE7DA"));
    CHECK(StateColor::darkModeColorFor(wxColour("#FEFEFE")) == wxColour("#141517"));
    CHECK(StateColor::darkModeColorFor(wxColour("#F1754E")) == wxColour("#8DB8FF"));
}

TEST_CASE("Applying the theme twice gives the same color", "[ThemeColors]")
{
    for (const bool dark : {false, true}) {
        const ThemeGuard theme(dark);
        for (const auto& [color, unused] : StateColor::GetDarkMap()) {
            const wxColour once = StateColor::darkModeColorFor(color);
            INFO((dark ? "dark: " : "light: ") << color.GetAsString(wxC2S_HTML_SYNTAX).ToStdString());
            CHECK(StateColor::darkModeColorFor(once) == once);
        }
    }
}

// Windows keep the color they were painted with, so switching has to work from the themed color alone.
TEST_CASE("Switching the theme gives the same color as starting in it", "[ThemeColors]")
{
    for (const auto& [color, unused] : StateColor::GetDarkMap()) {
        INFO(color.GetAsString(wxC2S_HTML_SYNTAX).ToStdString());
        StateColor::SetDarkMode(true);
        const wxColour dark = StateColor::darkModeColorFor(color);
        StateColor::SetDarkMode(false);
        const wxColour light = StateColor::darkModeColorFor(color);

        CHECK(StateColor::lightModeColorFor(dark) == light);
        StateColor::SetDarkMode(true);
        CHECK(StateColor::darkModeColorFor(light) == dark);
        StateColor::SetDarkMode(false);
    }
}

TEST_CASE("Icons follow the theme", "[ThemeColors]")
{
    using Slic3r::GUI::BitmapCache;
    const auto dark  = BitmapCache::theme_replaces("param_wall", true);
    const auto light = BitmapCache::theme_replaces("param_wall", false);
    CHECK(dark.at("#009688") == "#ECE7DA");
    CHECK(light.at("#009688") == "#2B2D31");

    // White is only recolored where it is drawn on the accent color.
    CHECK(dark.count("#fff;") == 0);
    CHECK(BitmapCache::theme_replaces("check_on", true).at("#fff;") == "#141517;");
    CHECK(BitmapCache::theme_replaces("check_on", false).count("#fff;") == 0);

    // The logo keeps its own colors.
    CHECK(BitmapCache::theme_replaces("OrcaSlicer_about", true).count("#009688") == 0);
}

// The canvas loads its icons by file, with a separate file for the dark theme.
TEST_CASE("Canvas icons take their theme from the file name", "[ThemeColors]")
{
    using Slic3r::GUI::BitmapCache;
    CHECK(BitmapCache::is_dark_icon("/x/toolbar_move_dark.svg", false));
    CHECK(BitmapCache::is_dark_icon("/x/canvas_menu_dark_hover.svg", false));
    CHECK(BitmapCache::is_dark_icon("/x/no_other_version.svg", true));
    CHECK_FALSE(BitmapCache::is_dark_icon("/x/no_other_version.svg", false));
}
