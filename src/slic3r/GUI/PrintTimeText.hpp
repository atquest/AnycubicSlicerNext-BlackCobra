#pragma once

#include "libslic3r/PrintTime.hpp"

#include <ctime>
#include <string>

namespace Slic3r::GUI {

// Texts about print times, shared by the preview and the top bar. All return translated UTF-8.

std::string duration_text(double seconds);
// The same, with seconds below an hour: "53 min 49 s". For parts of a print.
std::string exact_duration_text(double seconds);
std::string clock_text(std::time_t time);
// "done at 13:14", with the day when it is not today.
std::string finish_text(const PrintTime::FinishTime& finish);
// "27 min left", or "done" at the end of the print. A short text leaves out the minutes from a day on.
std::string remaining_text(double seconds, bool short_text = false);
// How much longer or shorter than the previous slice.
std::string delta_text(double seconds);
// What was changed since the previous slice, at most three names. Empty when nothing was.
std::string changes_text(const PrintTime::SliceDelta& delta);

// A difference below this is not worth mentioning.
constexpr double SAME_TIME_SECONDS = 30.;

} // namespace Slic3r::GUI
