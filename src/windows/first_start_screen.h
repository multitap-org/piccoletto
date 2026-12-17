#pragma once

// FIRST START: shown once, before HOME, the first time piccoletto opens
// (piccoletto_settings_first_start_shown). It asks SETTINGS' top rows, in
// SETTINGS' order and with its labels: DEVICE NAME (prefilled with the
// default name), THEME, HD FONT and LANGUAGE. One screen, one START (no SKIP:
// START with the defaults is the skip); everything stays changeable in
// SETTINGS. THEME, HD FONT and LANGUAGE apply as they're picked (the screen
// is its own preview); the name is kept at START. The header is HOME's
// (the name, ROTATE), with no back: there is nothing behind it yet.
// Mockup: piccolo-agents docs/mockups/piccoletto-first-start.

#include <cstdint>

#include "localization.h"
#include "piccoletto_settings.h"
#include "touch_ui.h"

struct FirstStartScreen
{
    char  name[PHONE_NAME_SIZE] = {};   // DEVICE NAME as typed (kept at START)
    bool  focus_name = false;           // the name field takes the keyboard's focus at the next frame (the desktop)
    float scroll = 0.0f;                // the fields, when they don't fit (retro pixels)
    bool  theme_list_open = false;      // THEME's list, over the screen
    float theme_scroll = 0.0f;
};

enum class FirstStartPress
{
    none,
    start,    // START (the button, ENTER on the desktop's keyboard, the gamepad's START)
    rotate,
};

// `guide_height`: the bottom strip the button guide's line takes (retro
// pixels; 0: none): the screen ends above it. `enter_starts`: ENTER in the
// name field is START (a real keyboard; a phone's own keyboard's ✓ only
// closes it). What THEME, HD FONT and LANGUAGE changed goes in *change.
FirstStartPress first_start_screen_draw(FirstStartScreen* screen, const TouchUi* ui, const Localization* strings,
                                        const PiccolettoSettings* settings, SettingsChange* change, float guide_height,
                                        bool enter_starts);

// THEME's list over FIRST START while screen->theme_list_open (call after
// the screen's window), as SETTINGS'.
void first_start_screen_draw_theme_list(FirstStartScreen* screen, const TouchUi* ui, const Localization* strings,
                                        const PiccolettoSettings* settings, SettingsChange* change);
