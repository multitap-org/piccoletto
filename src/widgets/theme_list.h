#pragma once

// THEME's list over a screen (SETTINGS, FIRST START): piccolo's fourteen
// built-in themes as its THEME lists them, sorted by name, "(HD)" after an
// HD theme's, the palette indicator before each (three chips: BACKGROUND,
// BUTTONS, the highlight), the current one outlined and checked. A tap on a
// theme picks it (and HD FONT with it, piccoletto_theme_pick); a tap outside
// closes the list.

#include "localization.h"
#include "piccoletto_settings.h"
#include "touch_ui.h"

// In its own overlay (call after the screen's window). False when the list
// closes (a theme picked, or a tap outside). What was picked goes in *change.
// `scroll`: the list's own (retro pixels), kept by the screen; the rows that
// don't fit scroll by a drag, the wheel or the gamepad's focus.
bool theme_list_draw(const TouchUi* ui, const Localization* strings, const PiccolettoSettings* settings, SettingsChange* change,
                     float* scroll);

// The palette indicator: `theme`'s three chips from (x, y), `height` tall
// (retro pixels). Returns their width.
float theme_list_swatches(const TouchUi* ui, RetroUiTheme theme, float x, float y, float height);
