#pragma once

#include "libslic3r/Color.hpp"

#include <optional>
#include <string>
#include <vector>

namespace Slic3r::GUI {

class ImGuiWrapper;
class Plater;

// The card with the print time at the top right of the preview, above the legend: total, finish
// time, what changed since the previous slice, and how the time is divided over the line types.
class TimePanel
{
public:
    struct Share
    {
        ColorRGBA color;
        float     seconds{0.f};
    };

    struct Data
    {
        double             total_seconds{0.};
        bool               can_compare{false}; // the displayed G-code is a slice of the current plate, in normal mode
        std::vector<Share> shares;             // empty leaves out the bar
    };

    // Draws the card with its top right corner at (right, top) and returns its height.
    float render(ImGuiWrapper& imgui, Plater& plater, const Data& data, float right, float top, float width, float scale);

    static float min_width(float scale) { return 320.f * scale; }

private:
    void render_inputs(Plater& plater, float width, float scale);

    // Text being typed. Follows the plater when the field does not have the focus.
    std::string m_start_text;
    std::string m_warmup_text;
    bool        m_start_active{false};
    bool        m_warmup_active{false};
    // The values in use before the typing.
    std::optional<int> m_start_before;
    std::optional<int> m_warmup_before;
};

} // namespace Slic3r::GUI
