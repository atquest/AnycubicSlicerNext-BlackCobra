#include "TimePanel.hpp"

#include "I18N.hpp"
#include "ImGuiWrapper.hpp"
#include "PartPlate.hpp"
#include "Plater.hpp"
#include "PrintTimeText.hpp"
#include "libslic3r/Color.hpp"
#include "libslic3r/PrintTime.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace Slic3r::GUI {

namespace {

// The card is dark in both themes, like the legend below it.
const ImVec4 COL_TEXT{1.f, 1.f, 1.f, 1.f};
const ImVec4 COL_MUTED{0.72f, 0.72f, 0.74f, 1.f};
const ImVec4 COL_LONGER{1.f, 0.65f, 0.28f, 1.f};
const ImVec4 COL_SHORTER{0.42f, 0.83f, 0.47f, 1.f};
const ImVec4 COL_LINE{1.f, 1.f, 1.f, 0.16f};
const ImVec4 COL_FIELD{1.f, 1.f, 1.f, 0.10f};

void text(const ImVec4& color, const std::string& str)
{
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(str.c_str());
    ImGui::PopStyleColor();
}

float text_width(const std::string& str) { return ImGui::CalcTextSize(str.c_str()).x; }

// Shows the time of day in the finish text brighter than the words around it.
void finish_line(const std::string& line, const std::string& clock, ImVec2 pos)
{
    const std::size_t at    = line.find(clock);
    const std::string before = line.substr(0, at);
    const std::string after  = at == std::string::npos ? std::string() : line.substr(at + clock.size());

    ImGui::SetCursorPos(pos);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.f, ImGui::GetStyle().ItemSpacing.y));
    text(COL_MUTED, before);
    if (at != std::string::npos) {
        ImGui::SameLine();
        text(COL_TEXT, clock);
    }
    if (!after.empty()) {
        ImGui::SameLine();
        text(COL_MUTED, after);
    }
    ImGui::PopStyleVar();
}

void separator(float padding, float width, float scale)
{
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const float  y   = pos.y + 3.f * scale;
    ImGui::GetWindowDrawList()->AddLine({pos.x + padding, y}, {pos.x + width - padding, y}, ImGui::GetColorU32(COL_LINE));
    ImGui::Dummy({0.f, 7.f * scale});
}

void share_bar(const std::vector<TimePanel::Share>& shares, float padding, float width, float scale)
{
    float total = 0.f;
    for (const TimePanel::Share& share : shares)
        total += share.seconds;
    if (total <= 0.f)
        return;

    const float  height = 8.f * scale;
    const float  length = width - 2.f * padding;
    const ImVec2 pos    = ImGui::GetCursorScreenPos();
    float        x      = pos.x + padding;
    for (const TimePanel::Share& share : shares) {
        const float share_length = length * share.seconds / total;
        ImGui::GetWindowDrawList()->AddRectFilled({x, pos.y}, {x + share_length, pos.y + height},
                                                  ImGui::GetColorU32(ImGuiWrapper::to_ImVec4(share.color)));
        x += share_length;
    }
    ImGui::Dummy({0.f, height + 4.f * scale});
}

std::optional<int> parse_warmup_minutes(const std::string& typed)
{
    if (typed.empty() || typed.size() > 2 || !std::all_of(typed.begin(), typed.end(), [](unsigned char c) { return std::isdigit(c) != 0; }))
        return std::nullopt;
    const int minutes = std::stoi(typed);
    return minutes <= Plater::MAX_WARMUP_MINUTES ? std::optional<int>(minutes) : std::nullopt;
}

std::string minute_of_day_text(int minute)
{
    const auto digits = [](int value) { return (value < 10 ? "0" : "") + std::to_string(value); };
    return digits(minute / 60) + ":" + digits(minute % 60);
}

// Returns true when the text has changed.
bool input(const char* id, const std::string& hint, std::string& value, bool& active, float width, float scale)
{
    ImGui::PushStyleColor(ImGuiCol_FrameBg, COL_FIELD);
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, COL_FIELD);
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, COL_FIELD);
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, COL_MUTED);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(6.f * scale, 3.f * scale));
    ImGui::PushItemWidth(width);
    const bool changed = ImGui::InputTextWithHint(id, hint.c_str(), &value, ImGuiInputTextFlags_AutoSelectAll);
    active             = ImGui::IsItemActive();
    ImGui::PopItemWidth();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
    return changed;
}

} // namespace

void TimePanel::render_inputs(Plater& plater, float width, float scale)
{
    // A valid value applies while it is being typed. Text that is no valid value brings back the value from before the
    // typing, so that leaving the field does not keep a part of it: the "9" of "90" minutes.
    if (!m_start_active) {
        m_start_before = plater.print_start_minute();
        m_start_text   = m_start_before ? minute_of_day_text(*m_start_before) : std::string();
    }
    if (!m_warmup_active) {
        m_warmup_before = plater.warmup_minutes();
        m_warmup_text   = m_warmup_before ? std::to_string(*m_warmup_before) : std::string();
    }

    // TRN Label of a field for the time of day at which the print will be started.
    const std::string start_label = _u8L("Start time");
    // TRN Label of a field for how long the printer heats up and prepares before it prints, in minutes.
    const std::string warmup_label = _u8L("Warm-up (min)");
    const float       padding      = 12.f * scale;
    const float       gap          = 8.f * scale;
    const float       start_width  = 62.f * scale;
    const float       warmup_width = 36.f * scale;

    ImGui::SetCursorPosX(padding);
    ImGui::AlignTextToFramePadding();
    text(COL_MUTED, start_label);
    ImGui::SameLine(0.f, gap);
    // TRN Shown in the start time field when the print starts right away.
    if (input("##print_start_time", _u8L_CONTEXT("now", "Start time"), m_start_text, m_start_active, start_width, scale)) {
        const bool cleared = m_start_text.find_first_not_of(' ') == std::string::npos;
        const std::optional<int> minute = PrintTime::parse_minute_of_day(m_start_text);
        plater.set_print_start_minute(minute || cleared ? minute : m_start_before);
    }

    // On the next line when both do not fit next to each other.
    const float warmup_total = text_width(warmup_label) + gap + warmup_width;
    const float used         = padding + text_width(start_label) + gap + start_width + gap;
    if (used + warmup_total + padding <= width)
        ImGui::SameLine(width - padding - warmup_total);
    else
        ImGui::SetCursorPosX(padding);
    ImGui::AlignTextToFramePadding();
    text(COL_MUTED, warmup_label);
    ImGui::SameLine(0.f, gap);
    if (input("##print_warmup_time", "?", m_warmup_text, m_warmup_active, warmup_width, scale)) {
        const std::optional<int> minutes = parse_warmup_minutes(m_warmup_text);
        plater.set_warmup_minutes(minutes || m_warmup_text.empty() ? minutes : m_warmup_before);
    }
}

float TimePanel::render(ImGuiWrapper& imgui, Plater& plater, const Data& data, float right, float top, float width, float scale)
{
    if (data.total_seconds <= 0.)
        return 0.f;

    const float padding = 12.f * scale;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.f * scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.f * scale, 4.f * scale));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(1.f, 0.f, 0.f, 0.f));
    ImGui::SetNextWindowPos({right, top}, ImGuiCond_Always, {1.f, 0.f});
    ImGui::SetNextWindowBgAlpha(ImGuiWrapper::OVERLAY_ALPHA);
    ImGui::SetNextWindowSizeConstraints({width, 0.f}, {width, FLT_MAX});
    imgui.begin(std::string("PrintTime"), ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                              ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);

    const PrintTime::FinishTime finish       = plater.print_finish(data.total_seconds);
    const std::string           total        = duration_text(data.total_seconds);
    const std::string           clock        = clock_text(finish.finish);
    const std::string           finish_label = finish_text(finish);
    const std::string           warmup_note  = finish.excludes_warmup ? _u8L("Without warm-up") : std::string();

    // The total, with the finish time to the right of it, or below it when that does not fit.
    const float row_top = 10.f * scale;
    imgui.push_large_bold_font();
    const ImVec2 total_size = ImGui::CalcTextSize(total.c_str());
    ImGui::SetCursorPos({padding, row_top});
    text(COL_TEXT, total);
    imgui.pop_large_bold_font();

    const float line_height  = ImGui::GetTextLineHeight();
    const float column_width = std::max(text_width(finish_label), text_width(warmup_note));
    const bool  beside       = padding + total_size.x + padding + column_width + padding <= width;
    const float lines_height = line_height * (warmup_note.empty() ? 1.f : 2.f);
    float       y            = beside ? row_top + std::max(0.f, 0.5f * (total_size.y - lines_height)) : row_top + total_size.y + 2.f * scale;
    const auto  line_x       = [&](const std::string& line) { return beside ? width - padding - text_width(line) : padding; };
    finish_line(finish_label, clock, {line_x(finish_label), y});
    y += line_height;
    if (!warmup_note.empty()) {
        ImGui::SetCursorPos({line_x(warmup_note), y});
        text(COL_MUTED, warmup_note);
        y += line_height;
    }
    ImGui::SetCursorPos({0.f, std::max(y, row_top + total_size.y) + 5.f * scale});

    separator(padding, width, scale);
    render_inputs(plater, width, scale);

    if (data.can_compare) {
        const int print_index = plater.get_partplate_list().get_curr_plate()->get_print_index();
        if (const std::optional<PrintTime::SliceDelta> delta = plater.slice_history().delta(print_index)) {
            separator(padding, width, scale);
            const bool   same  = std::abs(delta->seconds) < SAME_TIME_SECONDS;
            const ImVec4 color = same ? COL_MUTED : delta->seconds > 0. ? COL_LONGER : COL_SHORTER;
            ImGui::PushTextWrapPos(width - padding);
            ImGui::SetCursorPosX(padding);
            text(color, delta_text(delta->seconds));
            if (const std::string changes = changes_text(*delta); !changes.empty()) {
                ImGui::SetCursorPosX(padding);
                text(COL_MUTED, changes);
            }
            ImGui::PopTextWrapPos();
        }
    }

    ImGui::Dummy({0.f, 2.f * scale});
    if (!data.shares.empty())
        share_bar(data.shares, padding, width, scale);

    const float height = ImGui::GetWindowSize().y;
    imgui.end();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    return height;
}

} // namespace Slic3r::GUI
