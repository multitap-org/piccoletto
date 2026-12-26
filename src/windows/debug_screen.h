#pragma once

// DEBUG: a list of previews, each a screen or a card with example data (no
// host, no device needed), under the build's version and commit (Andrés,
// 2026-12-25, as piccolo's MENU > DEBUG). Reached from SETTINGS.

#include <cstdint>

#include "localization.h"
#include "screens.h"
#include "touch_ui.h"

struct DebugScreen
{
    float scroll = 0.0f;   // retro pixels
};

// `build`: the line that says which build this is. `names`: the previews'
// labels. *picked is set to the one tapped (-1 if none).
NavRequest debug_screen_draw(DebugScreen* screen, const TouchUi* ui, const Localization* strings, const char* build,
                             const char* const* names, int32_t count, int32_t* picked);
