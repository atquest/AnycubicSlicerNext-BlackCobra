#pragma once

#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/QuickSettings.hpp"

#include <wx/scrolwin.h>

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class Button;
class Label;
class wxBoxSizer;
class wxPanel;
class wxSizer;

namespace Slic3r {
namespace GUI {

class Field;
class Tab;

// The process settings that are changed most, plus the ones the user pinned. It holds no values of its own: every
// change is written to the process preset the way an edit in the full list of settings is.
class QuickSettingsPanel : public wxScrolledWindow
{
public:
    // Called with the key of a setting whose pin is clicked.
    using TogglePin = std::function<void(const std::string& key)>;

    QuickSettingsPanel(wxWindow* parent, TogglePin toggle_pin);
    ~QuickSettingsPanel() override;

    // The process settings to show. They come and go with the main window's tabs.
    void set_tab(Tab* tab);
    void set_pins(const QuickSettings::PinnedSettings& pins);

    // Shows the current values. Cheap when nothing changed.
    void refresh_values();
    // Makes all controls again, for another scale or theme.
    void rebuild();

private:
    class Fields;

    struct Row
    {
        std::string key;
        wxSizer*    sizer{nullptr};
        Label*      title{nullptr};
        Field*      field{nullptr};           // null when the setting can only be edited in the full list
        Button*     previous{nullptr};        // sets the value of the last slice back
        std::string previous_value;           // serialized
        bool        hide_unavailable{false};  // hide the row when the setting does nothing, instead of disabling it
    };

    struct GoalButton
    {
        QuickSettings::GoalValues values;
        std::string               profile; // empty when no profile has the layer height
        Button*                   button{nullptr};
    };

    struct HeightButton
    {
        double  layer_height{0.};
        Button* button{nullptr};
    };

    void add_goals(wxBoxSizer* sizer);
    void add_layer_heights(wxBoxSizer* sizer);
    // The id of a setting in the tab: that of the first value when it has several.
    std::string option_id(const std::string& key) const;
    void add_row(wxBoxSizer* sizer, const std::string& key, const wxString& title, bool pinned, bool hide_unavailable = false);
    void add_pinned(wxBoxSizer* sizer);

    void update_goals();
    void update_row(Row& row);
    void apply_goal(const GoalButton& goal);
    void apply_values(const std::vector<std::pair<std::string, std::string>>& values);

    std::vector<QuickSettings::Profile>    system_profiles() const;
    std::vector<QuickSettings::GoalValues> goals() const;

    TogglePin                     m_toggle_pin;
    Tab*                          m_tab{nullptr};
    QuickSettings::PinnedSettings m_pins;

    wxPanel*                  m_content{nullptr};
    std::unique_ptr<Fields>   m_fields;
    std::vector<Row>          m_rows;
    std::vector<GoalButton>   m_goal_buttons;
    std::vector<HeightButton> m_height_buttons;
    Label*                    m_goal_text{nullptr};

    // What the controls were made for: they are made again when the printer offers other profiles.
    std::vector<QuickSettings::Profile> m_built_for;
    bool                                m_stale{true};
    // What the fields show. They are left alone while this is still the config, so typing is not disturbed.
    DynamicPrintConfig m_shown;
};

} // namespace GUI
} // namespace Slic3r
