#pragma once

// SETTINGS (HOME's ☰ > MENU): this phone's name, theme, HD font, language, vibrate on
// press, the touch pad's four opacities, REMOTE PLAY's shader and pacing, the
// paired hosts (FORGET), about. One column under a fixed header; drag to
// scroll when it doesn't fit. What a setting does is in the help bar at the
// bottom, piccolo's, for the one touched, focused or under the mouse: never under
// the control (Andrés, 2026-12-26).

#include <cstdint>

#include "localization.h"
#include "piccoletto_settings.h"
#include "screens.h"
#include "touch_ui.h"

struct SettingsScreen
{
    float scroll = 0.0f;              // retro pixels
    bool  theme_list_open = false;    // THEME's list, over the screen
    float theme_scroll = 0.0f;        // ...scrolled (retro pixels)
    int32_t help_row = -1;            // the setting the help bar explains (-1: none), and the row the keys were on
    int32_t focus_row = -1;
    int32_t beacon_shown = -1;        // PAIRED DEVICES: the row whose beacon URL is shown (its link tapped)
};

// A paired host's row in PAIRED DEVICES.
struct SettingsPairedRow
{
    const char* name    = "";
    const char* kind    = "";   // PICCOLO, PICCOLINO...
    const char* granted = "";   // what it lets this phone use, translated ("-" for nothing)
    const char* beacon  = "";   // its own beacon server's URL ("" = the default one: no link)
};

// `paired`: the paired hosts. *forget is set to the index of the one
// whose FORGET was tapped (-1 if none). What was changed goes in *change (the app sets it after the frame).
NavRequest settings_screen_draw(SettingsScreen* screen, const TouchUi* ui, const Localization* strings,
                                const PiccolettoSettings* settings, SettingsChange* change, const char* version,
                                const SettingsPairedRow* paired, int32_t paired_count, int32_t* forget);

// THEME's list (theme_list.h) over SETTINGS while screen->theme_list_open, in
// its own overlay (call after the screen's window): a tap on a theme picks it
// and closes the list, a tap outside closes it.
void settings_screen_draw_theme_list(SettingsScreen* screen, const TouchUi* ui, const Localization* strings,
                                     const PiccolettoSettings* settings, SettingsChange* change);
