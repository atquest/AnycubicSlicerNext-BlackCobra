#include "StateColor.hpp"
#include <algorithm>
#include <cmath>
#include <wx/colour.h>
#include <map>
#include <tuple>
#include <wx/string.h>

static bool gDarkMode = false;

static bool operator<(wxColour const &l, wxColour const &r) { return l.GetRGBA() < r.GetRGBA(); }

// The source code names every color by its original light value. These two maps turn that name into
// the color on screen: a name missing from gLightColors is shown as it is in the light theme.
// The values in a map have to be unique and may not be a name themselves, because switching the theme
// looks up the name of a color that is already on screen.
static const std::map<wxColour, wxColour> gDarkColors{
    {"#009688", "#ECE7DA"}, // rgb(0, 150, 136)    ORCA color
    {"#1F8EEA", "#6EA6F5"}, // rgb(31, 142, 234)   ???
    {"#FF6F00", "#FF9A52"}, // rgb(255, 111, 0)    Secondary color
    {"#D01B1B", "#FF7B7B"}, // rgb(208, 27, 27)    ???
    {"#262E30", "#E4E2DB"}, // rgb(38, 46, 48)     Button text color | Input Text Color
    {"#DFDFDF", "#34363B"}, // rgb(223, 223, 223)  Button Background color
    {"#D4D4D4", "#44474D"}, // rgb(212, 212, 212)  Button Background color on Hover
    {"#6B6A6A", "#8E908F"}, // rgb(107, 107, 106)  Button Dimmed text
    {"#26A69A", "#D3CDBD"}, // rgb(0, 150, 136)    Button Confirm Color hover | ORCA Color Hover
    {"#6B6B6A", "#A9AAA7"}, // rgb(107, 107, 106)  Input box side text
    {"#2C2C2E", "#C9C8C3"}, // rgb(44, 44, 46)     ???
    {"#6B6B6B", "#A9AAA8"}, // rgb(107, 107, 107)  Disabled Text
    {"#ACACAC", "#6E7075"}, // rgb(172, 172, 172)  Disabled Text on boxes | Dimmed Elements
    {"#EEEEEE", "#2E3034"}, // rgb(238, 238, 238)  Separator Line | Title Line Color
    {"#E8E8E8", "#34363C"}, // rgb(232, 232, 232)  ???
    {"#323A3D", "#D6D4CD"}, // rgb(50, 58, 61)     Softer text color
    {"#FFFFFF", "#1F2023"}, // rgb(255, 255, 255)  Window background
    {"#F8F8F8", "#26282C"}, // rgb(248, 248, 248)  Sidebar > Titlebar > Gradient Top | BBL monitor page titlebar bg
    {"#F1F1F1", "#26282D"}, // rgb(241, 241, 241)  Sidebar > Titlebar > Gradient Bottom
    {"#3B4446", "#111214"}, // rgb(59, 68, 78)     Top Bar / Main tab bar bg color
    {"#CECECE", "#3C3E43"}, // rgb(206, 206, 206)  Sidebar wxPanel bg | 
    {"#DBFDD5", "#2B2E32"}, // rgb(219, 253, 213)  Not Used anymore // Was used for BBS combo boxes etc
    {"#000000", "#F4F2EC"}, // rgb(0, 0, 0)        Mostly Text color wxBlack
    {"#F4F4F4", "#26282E"}, // rgb(244, 244, 244)  ???
    {"#DBDBDB", "#45484E"}, // rgb(219, 219, 219)  Input/Combo Box Border Color
    {"#EDFAF2", "#2A2C30"}, // rgb(229, 240, 238)  Not Used anymore // Was used for BBS Combo / Dropdown focused background color
    {"#323A3C", "#D6D4CE"}, // rgb(50, 58, 60)     Text color used on search list | 
    {"#303A3C", "#D6D4CF"}, // rgb(48, 58, 60)     Object Table > Column header text color | StaticBox Border Color
    {"#FEFFFF", "#17181A"}, // rgb(254, 255, 255)  Side Tabbar bg | 
    {"#A6A9AA", "#2E3035"}, // rgb(166, 169, 170)  Seperator color
    {"#363636", "#C9C8C2"}, // rgb(54, 54, 54)     Sidebar > Parameter Label/Title color | Sidebar tab text | Create Filament window text
    {"#F0F0F1", "#27282B"}, // rgb(240, 240, 241)  Disabled element background // ORCA Used better background color for dark mode
    {"#9E9E9E", "#55585E"}, // rgb(158, 158, 158)  ???
    {"#D7E8DE", "#2B2D32"}, // rgb(215, 232, 222)  Not Used anymore // Leftover from BBS
    {"#2B3436", "#85878A"}, // rgb(43, 52, 54)     Not Used anymore // Leftover from BBS. Was used as main fill color of icons
    {"#ABABAB", "#ABABAB"},
    {"#D9D9D9", "#15161B"}, // rgb(217, 217, 217)  Sidebar > Toggle button track color
    {"#FFFEFE", "#D6D4CC"}, // rgb(255, 254, 254)  Sidebar > Toggle button thumb color
    {"#EBF9F0", "#2B2D33"},
    //{"#F0F0F0", "#4C4C54"},
    // ORCA
    {"#BFE1DE", "#3B3C3D"}, // rgb(191, 225, 222)  Dropdown checked item background color > ORCA color with %25 opacity
    {"#E5F0EE", "#2B2C2E"}, // rgb(229, 240, 238)  Combo / Dropdown focused background color > ORCA color with %10 opacity
    {"#FEFEFE", "#141517"}, // rgb(254, 254, 254)  Text and icons on the accent color
    {"#FFFFFC", "#15161A"}, // rgb(255, 255, 252)  Input box background
    {"#F1754E", "#8DB8FF"}, // rgb(241, 117, 78)   Text of a modified value
    {"#F1754F", "#8DB8FE"}, // rgb(241, 117, 79)   Background of a modified value
    {"#00897B", "#C2BBA9"}, // rgb(0, 137, 123)    Accent, pressed
    // Title and tab bar, which is dark in both themes
    {"#3B4447", "#2A2C31"}, // Hovered item
    {"#FEFEFD", "#F4F2ED"}, // Selected tab, title
    {"#CECECD", "#A9AAA9"}, // Other tabs
    {"#009689", "#ECE7D9"}, // Slice and print buttons
    {"#26A69B", "#D3CDBC"}, // Slice and print buttons, hovered
    {"#00897C", "#C2BBA8"}, // Slice and print buttons, pressed
    {"#FEFEFC", "#141518"}, // Text of the slice and print buttons
    {"#6B6C6B", "#26282B"}, // Slice and print buttons, disabled
    {"#ACACAD", "#8E908E"}, // Text of the slice and print buttons, disabled
};

static const std::map<wxColour, wxColour> gLightColors{
    {"#009688", "#2B2D31"}, // Accent
    {"#26A69A", "#4A4D54"}, // Accent, hovered
    {"#BFE1DE", "#DDDBD3"}, // Checked item in a drop-down list
    {"#E5F0EE", "#F2F0EA"}, // Focused drop-down list
    {"#6B6B6B", "#5E5F62"}, // Captions, hints and unselected labels
    {"#FF6F00", "#B54A00"}, // Warnings
    {"#F1754E", "#1A57B0"}, // Text of a modified value
    {"#F1754F", "#1A57B1"}, // Background of a modified value
    {"#FFFFFC", "#FFFEFF"}, // Input box background
    {"#00897B", "#1A1B1E"}, // Accent, pressed
    // Title and tab bar, see the dark theme
    {"#3B4446", "#26282F"},
    {"#3B4447", "#3E4148"},
    {"#FEFEFD", "#F4F2ED"},
    {"#CECECD", "#B9BAB9"},
    {"#009689", "#ECE7D9"},
    {"#26A69B", "#D3CDBC"},
    {"#00897C", "#C2BBA8"},
    {"#FEFEFC", "#141518"},
    {"#6B6C6B", "#3A3D44"},
    {"#ACACAD", "#B0B2B1"},
};

std::tuple<double, double, double> StateColor::GetLAB(const wxColour& color) {
    // Convert color to RGB color space
    double r = color.Red() / 255.0;
    double g = color.Green() / 255.0;
    double b = color.Blue() / 255.0;

    // Convert to XYZ color space
    double x = 0.412453*r + 0.357580*g + 0.180423*b;
    double y = 0.212671*r + 0.715160*g + 0.072169*b;
    double z = 0.019334*r + 0.119193*g + 0.950227*b;

    // Normalize XYZ values
    double x_n = x / 0.950456;
    double y_n = y / 1.0;
    double z_n = z / 1.088754;

    // Convert to LAB color space
    double epsilon = 0.008856;
    double kappa = 903.3;
    double fx = (x_n > epsilon) ? cbrt(x_n) : (kappa*x_n + 16.0) / 116.0;
    double fy = (y_n > epsilon) ? cbrt(y_n) : (kappa*y_n + 16.0) / 116.0;
    double fz = (z_n > epsilon) ? cbrt(z_n) : (kappa*z_n + 16.0) / 116.0;

    double l = 116.0 * fy - 16.0;
    double a = 500.0 * (fx - fy);
    double b_lab = 200.0 * (fy - fz);

    return std::tuple<double, double, double>(l, a, b_lab);
}

double StateColor::LAB_Delta_E(const wxColour& color1, const wxColour& color2) {
    auto [l1, a1, b1] = GetLAB(color1);
    auto [l2, a2, b2] = GetLAB(color2);
    return sqrt((l1 - l2) * (l1 - l2) + (a1 - a2) * (a1 - a2) + (b1 - b2) * (b1 - b2));
}

double StateColor::GetColorDifference(const wxColour& color1, const wxColour& color2) {
    return LAB_Delta_E(color1, color2);
}

double StateColor::GetLightness(const wxColour& color) {
    auto [l, a, b_lab] = GetLAB(color);
    return l;
}

// Function to lighten or darken a wxColour using LAB color space
wxColour StateColor::SetLightness(const wxColour& color, double lightness) {
    auto [l, a, b_lab] = GetLAB(color);

    // Clamp lightness value
    l = std::max(0.0, std::min(100.0, lightness));

    // Convert back to XYZ color space
    double fy_3 = (l + 16.0) / 116.0;
    double fx_3 = a / 500.0 + fy_3;
    double fz_3 = fy_3 - b_lab / 200.0;

    double epsilon = 0.008856;
    double kappa = 903.3;
    double x_3 = (fx_3 > epsilon) ? fx_3 * fx_3 * fx_3 : (116.0 * fx_3 - 16.0) / kappa;
    double y_3 = (l > kappa*epsilon) ? fy_3 * fy_3 * fy_3 : l / kappa;
    double z_3 = (fz_3 > epsilon) ? fz_3 * fz_3 * fz_3 : (116.0 * fz_3 - 16.0) / kappa;

    // Denormalize XYZ values
    double x = x_3 * 0.950456;
    double y = y_3 * 1.0;
    double z = z_3 * 1.088754;

    // Convert XYZ to RGB
    double r_new = 3.240479*x - 1.537150*y - 0.498535*z;
    double g_new = -0.969256*x + 1.875992*y + 0.041556*z;
    double b_new = 0.055648*x - 0.204043*y + 1.057311*z;

    // Clamp RGB values
    r_new = std::max(0.0, std::min(1.0, r_new));
    g_new = std::max(0.0, std::min(1.0, g_new));
    b_new = std::max(0.0, std::min(1.0, b_new));

    // Convert back to wxColour
    int r_int = static_cast<int>(r_new * 255);
    int g_int = static_cast<int>(g_new * 255);
    int b_int = static_cast<int>(b_new * 255);

    return wxColour(r_int, g_int, b_int);
}

wxColour StateColor::LightenDarkenColor(const wxColour& color, int amount) {
    auto [l, a, b_lab] = GetLAB(color);

    // Modify lightness
    l += amount;

    // Clamp lightness value
    l = std::max(0.0, std::min(100.0, l));

    // Convert back to XYZ color space
    double fy_3 = (l + 16.0) / 116.0;
    double fx_3 = a / 500.0 + fy_3;
    double fz_3 = fy_3 - b_lab / 200.0;

    double epsilon = 0.008856;
    double kappa = 903.3;
    double x_3 = (fx_3 > epsilon) ? fx_3 * fx_3 * fx_3 : (116.0 * fx_3 - 16.0) / kappa;
    double y_3 = (l > kappa*epsilon) ? fy_3 * fy_3 * fy_3 : l / kappa;
    double z_3 = (fz_3 > epsilon) ? fz_3 * fz_3 * fz_3 : (116.0 * fz_3 - 16.0) / kappa;

    // Denormalize XYZ values
    double x = x_3 * 0.950456;
    double y = y_3 * 1.0;
    double z = z_3 * 1.088754;

    // Convert XYZ to RGB
    double r_new = 3.240479*x - 1.537150*y - 0.498535*z;
    double g_new = -0.969256*x + 1.875992*y + 0.041556*z;
    double b_new = 0.055648*x - 0.204043*y + 1.057311*z;

    // Clamp RGB values
    r_new = std::max(0.0, std::min(1.0, r_new));
    g_new = std::max(0.0, std::min(1.0, g_new));
    b_new = std::max(0.0, std::min(1.0, b_new));

    // Convert back to wxColour
    int r_int = static_cast<int>(r_new * 255);
    int g_int = static_cast<int>(g_new * 255);
    int b_int = static_cast<int>(b_new * 255);

    return wxColour(r_int, g_int, b_int);
}

std::map<wxColour, wxColour> const & StateColor::GetDarkMap()
{
    return gDarkColors;
}

void StateColor::SetDarkMode(bool dark) { gDarkMode = dark; }

static std::map<wxColour, wxColour> revert(std::map<wxColour, wxColour> const & map)
{
    std::map<wxColour, wxColour> map2;
    for (auto &p : map) map2.emplace(p.second, p.first);
    return map2;
}

static wxColour lookup(std::map<wxColour, wxColour> const &map, wxColour const &color)
{
    auto iter = map.find(color);
    return iter == map.end() ? color : iter->second;
}

wxColour StateColor::themeColorFor(wxColour const &color, bool dark)
{
    // Colors of the other theme stay on screen until the switch reaches them.
    static const std::map<wxColour, wxColour> light_names = revert(gLightColors);
    return dark ? lookup(gDarkColors, lookup(light_names, color)) : lookup(gLightColors, color);
}

wxColour StateColor::lightModeColorFor(wxColour const &color)
{
    static const std::map<wxColour, wxColour> dark_names = revert(gDarkColors);
    return themeColorFor(lookup(dark_names, color), false);
}

wxColour StateColor::darkModeColorFor(wxColour const &color) { return themeColorFor(color, gDarkMode); }

StateColor::StateColor(wxColour const &color) { append(color, 0); }

StateColor::StateColor(wxString const &color) { append(color, 0); }

StateColor::StateColor(unsigned long color) { append(color, 0); }

void StateColor::append(wxColour const & color, int states)
{
    statesList_.push_back(states);
    colors_.push_back(color);
}

void StateColor::append(wxString const & color, int states)
{
    wxColour c1(color);
    append(c1, states);
}

void StateColor::append(unsigned long color, int states)
{
    if ((color & 0xff000000) == 0)
        color |= 0xff000000;
    wxColour cl; cl.SetRGBA((color & 0xff00ff00) | ((color & 0xff) << 16) | ((color >> 16) & 0xff));
    append(cl, states);
}

void StateColor::clear()
{
    statesList_.clear();
    colors_.clear();
}

int StateColor::states() const
{
    int states = 0;
    for (auto s : statesList_) states |= s;
    states = (states & 0xffff) | (states >> 16);
    if (takeFocusedAsHovered_ && (states & Hovered))
        states |= Focused;
    return states;
}

wxColour StateColor::defaultColor() {
    return colorForStates(0);
}

wxColour StateColor::colorForStates(int states)
{
    bool focused = takeFocusedAsHovered_ && (states & Focused);
    for (int i = 0; i < statesList_.size(); ++i) {
        int s = statesList_[i];
        int on = s & 0xffff;
        int off = s >> 16;
        if ((on & states) == on && (off & ~states) == off) {
            return darkModeColorFor(colors_[i]);
        }
        if (focused && (on & Hovered)) {
            on |= Focused;
            on &= ~Hovered;
            if ((on & states) == on && (off & ~states) == off) {
                return darkModeColorFor(colors_[i]);
            }
        }
    }
    return wxColour(0, 0, 0, 0);
}

wxColour StateColor::colorForStatesNoDark(int states)
{
    bool focused = takeFocusedAsHovered_ && (states & Focused);
    for (int i = 0; i < statesList_.size(); ++i) {
        int s = statesList_[i];
        int on = s & 0xffff;
        int off = s >> 16;
        if ((on & states) == on && (off & ~states) == off) {
            return colors_[i];
        }
        if (focused && (on & Hovered)) {
            on |= Focused;
            on &= ~Hovered;
            if ((on & states) == on && (off & ~states) == off) {
                return colors_[i];
            }
        }
    }
    return wxColour(0, 0, 0, 0);
}

int StateColor::colorIndexForStates(int states)
{
    for (int i = 0; i < statesList_.size(); ++i) {
        int s   = statesList_[i];
        int on  = s & 0xffff;
        int off = s >> 16;
        if ((on & states) == on && (off & ~states) == off) { return i; }
    }
    return -1;
}

bool StateColor::setColorForStates(wxColour const &color, int states)
{
    for (int i = 0; i < statesList_.size(); ++i) {
        if (statesList_[i] == states) {
            colors_[i] = color;
            return true;
        }
    }
    return false;
}

void StateColor::setTakeFocusedAsHovered(bool set) { takeFocusedAsHovered_ = set; }
