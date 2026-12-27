#include "QuickSettingsPanel.hpp"

#include "Field.hpp"
#include "GUI.hpp"
#include "GUI_App.hpp"
#include "I18N.hpp"
#include "OptionStateRegistry.hpp"
#include "OptionsGroup.hpp"
#include "PartPlate.hpp"
#include "Plater.hpp"
#include "Tab.hpp"
#include "Widgets/Button.hpp"
#include "Widgets/Label.hpp"
#include "Widgets/StateColor.hpp"
#include "Widgets/StaticLine.hpp"
#include "format.hpp"
#include "wxExtensions.hpp"

#include "libslic3r/Config.hpp"
#include "libslic3r/Preset.hpp"
#include "libslic3r/PresetBundle.hpp"
#include "libslic3r/PrintConfig.hpp"
#include "libslic3r/PrintTime.hpp"
#include "libslic3r/QuickSettings.hpp"

#include <wx/colour.h>
#include <wx/gdicmn.h>
#include <wx/numformatter.h>
#include <wx/panel.h>
#include <wx/sizer.h>
#include <wx/string.h>
#include <wx/window.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace Slic3r { namespace GUI {

void free_window(wxWindow* win);

namespace {

constexpr const char* LAYER_HEIGHT = "layer_height";
// Layer heights on one line. The widest profile set of a printer has six.
constexpr int HEIGHTS_PER_LINE = 6;
// Room for the earlier value of a setting.
constexpr int PREVIOUS_WIDTH = 104;
constexpr int FIELD_HEIGHT   = 28;

wxString goal_name(QuickSettings::Goal goal)
{
    switch (goal) {
    case QuickSettings::Goal::Draft:
        // TRN Print goal: fast, with thick layers.
        return _L_CONTEXT("Draft", "Print goal");
    case QuickSettings::Goal::Standard:
        // TRN Print goal: the usual quality.
        return _L_CONTEXT("Standard", "Print goal");
    case QuickSettings::Goal::Strong:
        // TRN Print goal: more walls and infill.
        return _L_CONTEXT("Strong", "Print goal");
    case QuickSettings::Goal::Fine:
        // TRN Print goal: thin layers, much detail.
        return _L_CONTEXT("Fine", "Print goal");
    }
    return {};
}

wxString height_text(double layer_height) { return wxNumberFormatter::ToString(layer_height, 2, wxNumberFormatter::Style_None); }

wxString goal_text(const QuickSettings::GoalValues& values)
{
    // TRN %1% is a layer height, %2% a number of walls, %3% an infill percentage, as in "0.20 mm, walls: 2, infill: 15%".
    return format_wxstr(_L("%1% mm, walls: %2%, infill: %3%%%"), height_text(values.layer_height), values.wall_loops, values.infill_percent);
}

bool is_vector(const ConfigOption& option) { return (int(option.type()) & int(coVectorType)) != 0; }

std::size_t value_count(const ConfigOption& option)
{
    return is_vector(option) ? static_cast<const ConfigOptionVectorBase&>(option).size() : 1;
}

// A button of a row of choices: green when it is the current one, and narrower than the standard types of button.
void style_choice(Button* button, bool active, const wxFont& font, int height)
{
    button->SetStyle(active ? ButtonStyle::Confirm : ButtonStyle::Regular, ButtonType::Expanded);
    button->SetFont(font);
    button->SetPaddingSize(button->FromDIP(wxSize(4, 3)));
    button->SetMinSize(button->FromDIP(wxSize(40, height)));
}

void style_goal(Button* button, bool active) { style_choice(button, active, Label::Body_14, 32); }
void style_height(Button* button, bool active) { style_choice(button, active, Label::Body_12, 24); }

// Settings with one value and an ordinary control. The others need the full list: a value per extruder, a text block, a plugin.
bool can_edit(const ConfigOptionDef& def, const ConfigOption& option)
{
    using GUIType = ConfigOptionDef::GUIType;
    return value_count(option) == 1 && !def.multiline && !def.is_code && !def.is_plugin_backed() && def.gui_flags != "serialized" &&
           (def.gui_type == GUIType::undefined || def.gui_type == GUIType::select_open || def.gui_type == GUIType::f_enum_open ||
            def.gui_type == GUIType::i_enum_open || def.gui_type == GUIType::one_string);
}

wxString setting_name(const Tab& tab, const ConfigOptionDef& def, const std::string& opt_id)
{
    const Tab::SettingRowState row = tab.setting_row_state(opt_id);
    if (!row.label.empty() && !row.multi)
        return row.label;
    return _(def.full_label.empty() ? def.label : def.full_label);
}

// The value as its field shows it, with the unit.
wxString value_text(const ConfigOptionDef& def, const ConfigOption& option)
{
    const std::string value = option.serialize();
    const auto        it    = std::find(def.enum_values.begin(), def.enum_values.end(), value);
    const std::size_t index = std::size_t(it - def.enum_values.begin());
    if (index < def.enum_labels.size())
        return _(def.enum_labels[index]);
    if (def.type == coBool || def.type == coBools)
        return value == "1" ? _L("On") : _L("Off");
    wxString text = from_u8(value);
    if (def.type == coFloat)
        text = double_to_string(option.getFloat());
    const bool own_unit = def.type == coPercent || def.type == coPercents || def.type == coFloatOrPercent || def.type == coFloatsOrPercents;
    if (!own_unit && !def.sidetext.empty())
        text += " " + _(def.sidetext);
    return text;
}

} // namespace

// Makes the fields of the settings tabs without the layout and the search index that come with a page of a tab.
class QuickSettingsPanel::Fields : public ConfigOptionsGroup
{
public:
    Fields(wxWindow* parent, Tab& tab) : ConfigOptionsGroup(parent, wxEmptyString, wxEmptyString, tab.get_config(), true)
    {
        m_on_change = [&tab](const t_config_option_key& opt_id, const boost::any& value) {
            tab.update_dirty();
            tab.on_value_change(opt_id, value);
        };
    }

    Field* add(const std::string& key, const ConfigOptionDef& def, bool vector)
    {
        const std::string opt_id = vector ? key + "#0" : key;
        const Option      option(def, opt_id);
        m_opt_map.emplace(opt_id, std::make_pair(key, vector ? 0 : -1));
        m_options.emplace(opt_id, option);
        Field* field = build_field(option).get();
        if (wxWindow* window = field->getWindow())
            m_window_sizes.push_back({window, window->GetMinSize(), window->GetSize()});
        return field;
    }

    // Outside Linux the windows of fields are kept for reuse, so they may not be destroyed with their parent.
    // A field does not set the height of a window it reuses, so give back the size from before the layout of this panel.
    void release_windows()
    {
        for (const WindowSize& size : m_window_sizes) {
            size.window->SetMinSize(size.min_size);
            size.window->SetSize(size.size);
            free_window(size.window);
        }
        m_window_sizes.clear();
        m_fields.clear();
    }

private:
    struct WindowSize
    {
        wxWindow* window;
        wxSize    min_size;
        wxSize    size;
    };
    std::vector<WindowSize> m_window_sizes;
};

QuickSettingsPanel::QuickSettingsPanel(wxWindow* parent, TogglePin toggle_pin)
    : wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL | wxTAB_TRAVERSAL), m_toggle_pin(std::move(toggle_pin))
{
    SetBackgroundColour(*wxWHITE);
    SetSizer(new wxBoxSizer(wxVERTICAL));
    SetScrollRate(0, FromDIP(20));
}

QuickSettingsPanel::~QuickSettingsPanel() = default;

void QuickSettingsPanel::set_tab(Tab* tab)
{
    if (m_tab == tab)
        return;
    m_tab   = tab;
    m_stale = true;
}

void QuickSettingsPanel::set_pins(const QuickSettings::PinnedSettings& pins)
{
    m_pins  = pins;
    m_stale = true;
}

std::vector<QuickSettings::Profile> QuickSettingsPanel::system_profiles() const
{
    std::vector<QuickSettings::Profile> profiles;
    for (const Preset& preset : m_tab->get_presets()->get_presets())
        if (preset.is_system && preset.is_visible && preset.is_compatible)
            if (const auto* height = preset.config.option<ConfigOptionFloat>(LAYER_HEIGHT))
                profiles.push_back({preset.name, height->value});
    return profiles;
}

std::vector<QuickSettings::GoalValues> QuickSettingsPanel::goals() const
{
    const DynamicPrintConfig& printer = wxGetApp().preset_bundle->printers.get_edited_preset().config;
    const auto*               nozzles = printer.option<ConfigOptionFloats>("nozzle_diameter");
    if (nozzles == nullptr || nozzles->values.empty())
        return {};
    const double first = nozzles->values.front();
    if (std::any_of(nozzles->values.begin(), nozzles->values.end(), [first](double nozzle) { return std::abs(nozzle - first) > EPSILON; }))
        return {};
    return QuickSettings::goals_for_nozzle(first);
}

void QuickSettingsPanel::rebuild()
{
    if (m_tab == nullptr)
        return;
    wxWindowUpdateLocker locker(this);
    if (m_fields) {
        m_fields->release_windows();
        m_fields.reset();
    }
    if (m_content != nullptr) {
        GetSizer()->Detach(m_content);
        m_content->Destroy();
    }
    m_rows.clear();
    m_goal_buttons.clear();
    m_height_buttons.clear();
    m_goal_text = nullptr;

    m_content = new wxPanel(this);
    m_content->SetBackgroundColour(*wxWHITE);
    m_fields    = std::make_unique<Fields>(m_content, *m_tab);
    m_built_for = system_profiles();
    m_stale     = false;

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    add_goals(sizer);
    add_layer_heights(sizer);
    add_row(sizer, "wall_loops", _L("Walls"), false);
    add_row(sizer, "sparse_infill_density", _L("Infill"), false);
    add_row(sizer, "sparse_infill_pattern", _L("Infill pattern"), false, true);
    add_row(sizer, "enable_support", _L("Support"), false);
    add_row(sizer, "support_type", _L("Support type"), false, true);
    add_row(sizer, "brim_type", _L("Brim"), false);
    add_row(sizer, "brim_width", _L("Brim width"), false, true);
    add_row(sizer, "ironing_type", _L("Ironing"), false);
    add_pinned(sizer);
    m_content->SetSizer(sizer);
    GetSizer()->Add(m_content, 0, wxEXPAND);

    wxGetApp().UpdateDarkUIWin(this);
    m_shown.clear();
    refresh_values();
}

void QuickSettingsPanel::add_goals(wxBoxSizer* sizer)
{
    const std::string default_profile = wxGetApp().preset_bundle->printers.get_edited_preset().config.opt_string("default_print_profile");

    auto* buttons = new wxBoxSizer(wxHORIZONTAL);
    for (const QuickSettings::GoalValues& values : goals()) {
        GoalButton goal{values, QuickSettings::find_profile(m_built_for, values.layer_height, default_profile),
                        new Button(m_content, goal_name(values.goal))};
        style_goal(goal.button, false);
        // Another profile can lead to other buttons, so not from the event of this one.
        goal.button->Bind(wxEVT_BUTTON, [this, goal](wxCommandEvent&) { CallAfter([this, goal] { apply_goal(goal); }); });
        if (goal.profile.empty()) {
            goal.button->EnableTooltipEvenDisabled();
            goal.button->SetToolTip(
                format_wxstr(_L("This printer has no profile with a layer height of %1% mm."), height_text(values.layer_height)));
        } else
            goal.button->SetToolTip(goal_text(values) + "\n" + from_u8(goal.profile));
        buttons->Add(goal.button, 1, wxLEFT, m_goal_buttons.empty() ? 0 : FromDIP(6));
        m_goal_buttons.push_back(goal);
    }
    const int margin = FromDIP(SidebarProps::ContentMargin());
    sizer->Add(buttons, 0, wxEXPAND | wxLEFT | wxRIGHT, margin);

    m_goal_text = new Label(m_content, Label::Body_12);
    m_goal_text->SetForegroundColour(wxColour("#6B6B6B"));
    sizer->AddSpacer(FromDIP(6));
    sizer->Add(m_goal_text, 0, wxEXPAND | wxLEFT | wxRIGHT, margin);
}

void QuickSettingsPanel::add_layer_heights(wxBoxSizer* sizer)
{
    add_row(sizer, LAYER_HEIGHT, _L("Layer height"), false);

    std::vector<double> heights;
    for (const QuickSettings::Profile& profile : m_built_for)
        heights.push_back(profile.layer_height);
    std::sort(heights.begin(), heights.end());
    heights.erase(std::unique(heights.begin(), heights.end(), [](double a, double b) { return std::abs(a - b) < EPSILON; }), heights.end());
    if (heights.size() < 2)
        return;

    auto* grid = new wxGridSizer(HEIGHTS_PER_LINE, FromDIP(4), FromDIP(4));
    for (double height : heights) {
        auto* button = new Button(m_content, height_text(height));
        style_height(button, false);
        button->Bind(wxEVT_BUTTON, [this, height](wxCommandEvent&) { apply_values({{LAYER_HEIGHT, ConfigOptionFloat(height).serialize()}}); });
        grid->Add(button, 0, wxEXPAND);
        m_height_buttons.push_back({height, button});
    }
    sizer->AddSpacer(FromDIP(6));
    sizer->Add(grid, 0, wxEXPAND | wxLEFT | wxRIGHT, FromDIP(SidebarProps::ContentMargin()));
}

void QuickSettingsPanel::add_row(wxBoxSizer* sizer, const std::string& key, const wxString& title, bool pinned, bool hide_unavailable)
{
    const ConfigOptionDef* def    = m_tab->get_config()->def()->get(key);
    const ConfigOption*    option = m_tab->get_config()->option(key);
    if (def == nullptr || option == nullptr)
        return;
    const std::string opt_id = option_id(key);

    Row row;
    row.key              = key;
    row.hide_unavailable = hide_unavailable;
    auto* line           = new wxBoxSizer(wxHORIZONTAL);
    row.sizer            = line;

    const int margin = FromDIP(SidebarProps::ContentMargin());
    if (pinned) {
        auto* pin = new ScalableButton(m_content, wxID_ANY, "pin_on", wxEmptyString, wxDefaultSize, wxDefaultPosition, wxBU_EXACTFIT | wxNO_BORDER,
                                       true, 14);
        pin->SetToolTip(_L("Remove from Quick"));
        // The row goes away with the pin, so not from its own event.
        pin->Bind(wxEVT_BUTTON, [this, key](wxCommandEvent&) { CallAfter([this, key] { m_toggle_pin(key); }); });
        line->Add(pin, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, margin);
    } else
        line->AddSpacer(margin);

    row.title = new Label(m_content, Label::Body_14, title, wxST_ELLIPSIZE_END);
    row.title->SetMinSize(FromDIP(wxSize(40, -1)));
    row.title->SetToolTip(title + "\n\n" + get_formatted_tooltip_text(*def, opt_id));
    line->Add(row.title, 1, wxALIGN_CENTER_VERTICAL | wxLEFT, pinned ? FromDIP(SidebarProps::ElementSpacing()) : 0);

    if (can_edit(*def, *option)) {
        row.field = m_fields->add(key, *def, is_vector(*option));
        if (dynamic_cast<const CheckBox*>(row.field) == nullptr)
            row.field->getWindow()->SetMinSize(wxSize(row.field->getWindow()->GetSize().x, FromDIP(FIELD_HEIGHT)));
        line->Add(row.field->getWindow(), 0, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(SidebarProps::ElementSpacing()));
        // A check box is much narrower than the other controls. All start at the same place.
        const int rest = Field::def_width_wider() * em_unit(this) - row.field->getWindow()->GetSize().x;
        if (rest > 0)
            line->AddSpacer(rest);
    } else {
        // TRN "All" is the name of the full list of settings.
        auto* open = new Button(m_content, _L("Edit in All"));
        open->SetStyle(ButtonStyle::Regular, ButtonType::Compact);
        open->SetFont(Label::Body_12);
        open->Bind(wxEVT_BUTTON, [this, key](wxCommandEvent&) { CallAfter([this, key] { m_tab->activate_option(key, wxEmptyString); }); });
        line->Add(open, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, FromDIP(SidebarProps::ElementSpacing()));
    }

    const std::size_t index = m_rows.size();
    row.previous            = new Button(m_content, wxEmptyString, "undo", wxBORDER_NONE, 12);
    row.previous->SetStyle(ButtonStyle::Regular, ButtonType::Compact);
    row.previous->SetFont(Label::Body_12);
    row.previous->SetPaddingSize(FromDIP(wxSize(4, 3)));
    row.previous->SetBackgroundColor(StateColor(std::make_pair(wxColour("#EEEEEE"), int(StateColor::Hovered)),
                                                std::make_pair(wxColour(*wxWHITE), int(StateColor::Normal))));
    row.previous->SetBorderColor(StateColor(std::make_pair(wxColour("#009688"), int(StateColor::Focused)),
                                            std::make_pair(wxColour(*wxWHITE), int(StateColor::Normal))));
    row.previous->SetTextColor(StateColor(wxGetApp().get_label_clr_modified()));
    row.previous->SetCenter(false);
    row.previous->SetMinSize(FromDIP(wxSize(PREVIOUS_WIDTH, 24)));
    row.previous->SetMaxSize(FromDIP(wxSize(PREVIOUS_WIDTH, 24)));
    row.previous->Bind(wxEVT_BUTTON, [this, index](wxCommandEvent&) { apply_values({{m_rows[index].key, m_rows[index].previous_value}}); });
    line->Add(row.previous, 0, wxALIGN_CENTER_VERTICAL | wxLEFT | wxRESERVE_SPACE_EVEN_IF_HIDDEN, FromDIP(SidebarProps::ElementSpacing()));
    line->AddSpacer(FromDIP(SidebarProps::ElementSpacing()));

    sizer->Add(line, 0, wxEXPAND | wxTOP, FromDIP(8));
    m_rows.push_back(row);
}

std::string QuickSettingsPanel::option_id(const std::string& key) const
{
    const ConfigOption* option = m_tab->get_config()->option(key);
    return option != nullptr && is_vector(*option) ? key + "#0" : key;
}

void QuickSettingsPanel::add_pinned(wxBoxSizer* sizer)
{
    auto* title = new ::StaticLine(m_content, false, _L("Pinned"), "pin");
    title->SetFont(Label::Head_14);
    title->SetForegroundColour("#363636");
    const int margin = FromDIP(SidebarProps::ContentMargin());
    sizer->Add(title, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);

    if (m_pins.keys().empty()) {
        // TRN "All" and "Quick" are the names of the two views of the settings.
        auto* hint = new Label(m_content, Label::Body_12, _L("Click the pin in front of a setting in All to have it here in Quick."), LB_AUTO_WRAP);
        hint->SetForegroundColour(wxColour("#6B6B6B"));
        sizer->Add(hint, 0, wxEXPAND | wxALL, margin);
        return;
    }
    // Many names say little without their group: "Default" and "First layer" exist for widths, speeds and accelerations.
    const auto group_title = [this](const std::string& key) { return into_u8(m_tab->setting_row_state(option_id(key)).group); };
    for (const QuickSettings::SettingGroup& group : QuickSettings::group_settings(m_pins.keys(), group_title)) {
        if (!group.title.empty()) {
            auto* caption = new Label(m_content, Label::Body_12, _(group.title));
            caption->SetForegroundColour(wxColour("#6B6B6B"));
            sizer->Add(caption, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, margin);
        }
        for (const std::string& key : group.keys)
            if (const ConfigOptionDef* def = m_tab->get_config()->def()->get(key))
                add_row(sizer, key, setting_name(*m_tab, *def, option_id(key)), true);
    }
    sizer->AddSpacer(margin);
}

void QuickSettingsPanel::refresh_values()
{
    if (m_tab == nullptr)
        return;
    const std::vector<QuickSettings::Profile> profiles = system_profiles();
    const bool same_profiles = std::equal(profiles.begin(), profiles.end(), m_built_for.begin(), m_built_for.end(),
                                          [](const QuickSettings::Profile& a, const QuickSettings::Profile& b) { return a.name == b.name; });
    if (m_stale || !same_profiles) {
        rebuild(); // comes back here
        return;
    }

    wxWindowUpdateLocker locker(this);
    if (m_shown.empty() || !m_tab->get_config()->equals(m_shown)) {
        m_fields->reload_config();
        m_shown = *m_tab->get_config();
    }
    update_goals();
    for (Row& row : m_rows)
        update_row(row);
    m_content->Layout();
    Layout();
    FitInside();
}

void QuickSettingsPanel::update_goals()
{
    const DynamicPrintConfig&                config = *m_tab->get_config();
    const std::optional<QuickSettings::Goal> active = QuickSettings::active_goal(config, goals());
    for (const GoalButton& goal : m_goal_buttons) {
        style_goal(goal.button, active == goal.values.goal);
        goal.button->Enable(!goal.profile.empty());
        if (active == goal.values.goal)
            m_goal_text->SetLabel(goal_text(goal.values));
    }
    if (m_goal_buttons.empty())
        m_goal_text->SetLabel(_L("There are no print goals for this nozzle size."));
    else if (!active)
        m_goal_text->SetLabel(_L("Own values"));

    const double layer_height = config.opt_float(LAYER_HEIGHT);
    for (const HeightButton& height : m_height_buttons)
        style_height(height.button, std::abs(height.layer_height - layer_height) < EPSILON);
}

void QuickSettingsPanel::update_row(Row& row)
{
    const OptionStateRegistry& registry = m_tab->option_state_registry();
    const wxString*            hidden   = registry.hidden_reason(row.key);
    const wxString*            disabled = registry.disabled_reason(row.key);
    const bool                 usable   = hidden == nullptr && disabled == nullptr;
    if (row.hide_unavailable) {
        m_content->GetSizer()->Show(row.sizer, usable);
        // Its reserved place would keep the line there.
        wxSizerItem* previous = row.sizer->GetItem(row.previous);
        previous->SetFlag(usable ? previous->GetFlag() | wxRESERVE_SPACE_EVEN_IF_HIDDEN : previous->GetFlag() & ~wxRESERVE_SPACE_EVEN_IF_HIDDEN);
        if (!usable)
            return;
    }
    if (row.field != nullptr)
        row.field->toggle(usable);

    // Compare with the last slice of this plate. Before the first one, with the profile.
    Plater*                         plater = wxGetApp().plater();
    const PartPlate*                plate  = plater->get_partplate_list().get_curr_plate();
    const PrintTime::SliceSnapshot* slice  = plate == nullptr ? nullptr : plater->slice_history().last(plate->get_print_index());
    const DynamicPrintConfig&       before = slice != nullptr ? slice->config : m_tab->get_presets()->get_selected_preset().config;
    const DynamicPrintConfig&       config = *m_tab->get_config();

    const bool changed = !QuickSettings::changed_keys(config, before, {row.key}).empty() &&
                         value_count(*before.option(row.key)) == value_count(*config.option(row.key));
    row.previous->Show(changed);
    if (!changed)
        return;
    const ConfigOption& option = *before.option(row.key);
    row.previous_value         = option.serialize();
    const wxString value       = value_text(*config.def()->get(row.key), option);
    // TRN %1% is the earlier value of a setting, as in "was 0.24 mm".
    const wxString text = format_wxstr(_L("was %1%"), value);
    if (row.previous->GetLabel() == text)
        return;
    row.previous->SetLabel(text);
    row.previous->SetToolTip(slice != nullptr ? format_wxstr(_L("%1% at the last slice. Click to set it back."), value) :
                                                format_wxstr(_L("%1% in the profile. Click to set it back."), value));
}

void QuickSettingsPanel::apply_goal(const GoalButton& goal)
{
    PresetCollection&         presets = *m_tab->get_presets();
    const DynamicPrintConfig& config  = *m_tab->get_config();
    if (presets.get_selected_preset().name != goal.profile) {
        // The walls and infill of an earlier goal are no changes of the user's to ask about.
        const DynamicPrintConfig before = config;
        if (QuickSettings::only_goal_changes(presets.current_dirty_options(), config, goals()))
            presets.discard_current_changes();
        if (!m_tab->select_preset(goal.profile)) {
            m_tab->load_config(before);
            return;
        }
    }
    apply_values(QuickSettings::goal_changes(config, goal.values));
}

void QuickSettingsPanel::apply_values(const std::vector<std::pair<std::string, std::string>>& values)
{
    try {
        m_tab->apply_preset_config_values(values);
    } catch (const std::exception& error) {
        show_error(this, from_u8(error.what()));
    }
}

}} // namespace Slic3r::GUI
