#include "PlateTimeStatus.hpp"

#include "GUI.hpp"
#include "I18N.hpp"
#include "PrintTimeText.hpp"
#include "Widgets/Label.hpp"
#include "Widgets/StateColor.hpp"
#include "format.hpp"
#include "libslic3r/PrintTime.hpp"

#include <wx/brush.h>
#include <wx/colour.h>
#include <wx/dcbuffer.h>
#include <wx/event.h>
#include <wx/font.h>
#include <wx/gdicmn.h>
#include <wx/panel.h>
#include <wx/pen.h>
#include <wx/string.h>
#include <wx/window.h>

#include <algorithm>

namespace Slic3r::GUI {

using PrintTime::PlateState;

namespace {

// The toolbar is dark in both themes, so these are not mapped for dark mode.
const wxColour& title_colour(PlateState state)
{
    static const wxColour white("#FFFFFF"), grey("#B4B8BA"), orange("#FFA64A"), red("#FF7B72");
    switch (state) {
    case PlateState::NotSliced: return grey;
    case PlateState::Stale: return orange;
    case PlateState::Failed: return red;
    default: return white;
    }
}

const wxColour& line_colour(PlateState state)
{
    static const wxColour grey("#6B7477"), cream("#ECE7DA"), green("#4CC35A"), orange("#FFA64A"), red("#F0554A");
    switch (state) {
    case PlateState::Slicing: return cream;
    case PlateState::Ready: return green;
    case PlateState::Stale: return orange;
    case PlateState::Failed: return red;
    default: return grey;
    }
}

wxString slicing_text(int percent)
{
    // TRN Progress of slicing. %1% is a percentage.
    return format_wxstr(_L("Slicing, %1%%%"), percent);
}

} // namespace

PlateTimeStatus::PlateTimeStatus(wxWindow* parent) : wxPanel(parent, wxID_ANY)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Bind(wxEVT_PAINT, &PlateTimeStatus::on_paint, this);
    update(m_data);
}

bool PlateTimeStatus::update(const Data& data)
{
    m_data = data;

    wxString title, detail;
    switch (data.state) {
    case PlateState::NotSliced: title = _L("Not sliced yet"); break;
    case PlateState::Slicing: title = slicing_text(std::clamp(data.percent, 0, 100)); break;
    case PlateState::Stale: title = _L("Changed, slice again"); break;
    case PlateState::Failed: title = _L("Slicing failed"); break;
    case PlateState::Ready:
        title  = from_u8(duration_text(data.total_seconds));
        detail = data.finish ? from_u8(finish_text(*data.finish)) : _L("all plates");
        break;
    }
    const wxString tooltip = data.finish && data.finish->excludes_warmup ? _L("Without warm-up") : wxString();
    if (GetToolTipText() != tooltip)
        SetToolTip(tooltip);
    m_title  = title;
    m_detail = detail;
    Refresh();

    const int width = text_width();
    if (width <= m_width)
        return false;
    m_width = width;
    InvalidateBestSize();
    SetMinSize(GetBestSize());
    return true;
}

void PlateTimeStatus::rescale()
{
    m_width = text_width();
    InvalidateBestSize();
    SetMinSize(GetBestSize());
    Refresh();
}

int PlateTimeStatus::text_width() const
{
    const auto extent = [this](const wxString& text, const wxFont& font) {
        int width = 0, height = 0;
        GetTextExtent(text, &width, &height, nullptr, nullptr, &font);
        return width;
    };
    int width = std::max(FromDIP(110), extent(m_detail, Label::Body_10));
    for (const wxString& text : {m_title, _L("Not sliced yet"), slicing_text(100), _L("Changed, slice again"), _L("Slicing failed")})
        width = std::max(width, extent(text, Label::Head_12));
    return width;
}

wxSize PlateTimeStatus::DoGetBestClientSize() const
{
    // On Linux the text can be scaled without the pixels: make room for both lines of text and the line under them.
    int text_height = 0;
    for (const wxFont* font : {&Label::Head_12, &Label::Body_10}) {
        int width = 0, height = 0;
        GetTextExtent("0", &width, &height, nullptr, nullptr, font);
        text_height += height;
    }
    return {m_width, std::max(FromDIP(34), text_height + FromDIP(4))};
}

void PlateTimeStatus::on_paint(wxPaintEvent&)
{
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(StateColor::darkModeColorFor(wxColour("#3B4446"))));
    dc.Clear();

    const wxSize size        = GetClientSize();
    const int    line_height = FromDIP(2);
    // As high as the buttons next to it, see SideButton.
    const int    button_height = FromDIP(24);

    dc.SetFont(Label::Head_12);
    dc.SetTextForeground(title_colour(m_data.state));
    const int title_height = dc.GetTextExtent(m_title).y;
    if (m_detail.empty()) {
        dc.DrawText(m_title, 0, std::max(0, (button_height - title_height) / 2));
    } else {
        dc.SetFont(Label::Body_10);
        const int detail_height = dc.GetTextExtent(m_detail).y;
        const int top           = std::max(0, (button_height - title_height - detail_height) / 2);
        dc.SetTextForeground(wxColour("#D0D4D6"));
        dc.DrawText(m_detail, 0, top + title_height);
        dc.SetFont(Label::Head_12);
        dc.SetTextForeground(title_colour(m_data.state));
        dc.DrawText(m_title, 0, top);
    }

    // The line under the text is the progress while slicing, and the state colour otherwise.
    dc.SetPen(*wxTRANSPARENT_PEN);
    dc.SetBrush(wxBrush(line_colour(PlateState::NotSliced)));
    dc.DrawRectangle(0, size.y - line_height, size.x, line_height);
    const int filled = m_data.state == PlateState::Slicing ? size.x * std::clamp(m_data.percent, 0, 100) / 100 : size.x;
    dc.SetBrush(wxBrush(line_colour(m_data.state)));
    dc.DrawRectangle(0, size.y - line_height, filled, line_height);
}

} // namespace Slic3r::GUI
