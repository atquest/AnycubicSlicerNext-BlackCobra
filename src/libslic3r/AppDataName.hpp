#pragma once

namespace Slic3r {

// Name of the per-user directory with the settings, presets and plugins, such as ~/Library/Application Support/<name>.
// Not SLIC3R_APP_KEY: OrcaSlicer can be installed as well, and the two must not write each other's settings.
inline constexpr const char* APP_DATA_NAME = "BlackCobra";

} // namespace Slic3r
