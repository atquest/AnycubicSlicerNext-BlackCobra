#pragma once

#include "libslic3r/PrintTime.hpp"

#include <wx/colour.h>
#include <wx/event.h>
#include <wx/gdicmn.h>
#include <wx/panel.h>
#include <wx/string.h>
#include <wx/window.h>

#include <optional>

namespace Slic3r::GUI {

// Print time and slice state next to the slice button. Not interactive.
class PlateTimeStatus : public wxPanel
{
public:
    struct Data
    {
        PrintTime::PlateState                state{PrintTime::PlateState::NotSliced};
        int                                  percent{0};       // while slicing
        double                               total_seconds{0.}; // when ready
        std::optional<PrintTime::FinishTime> finish;           // when ready; empty for all plates together
    };

    explicit PlateTimeStatus(wxWindow* parent);

    // Returns true when the panel needs more room than it has, so that the parent must lay out again.
    bool update(const Data& data);
    void rescale();

protected:
    wxSize DoGetBestClientSize() const override;

private:
    void on_paint(wxPaintEvent& event);
    int  text_width() const;

    Data     m_data;
    wxString m_title;
    wxString m_detail;
    int      m_width{0}; // only grows, so that the buttons next to it stay in place
};

} // namespace Slic3r::GUI
