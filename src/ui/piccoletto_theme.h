#pragma once

// THEME and HD FONT as the screens show and set them (FIRST START, SETTINGS):
// piccolo's fourteen built-in themes, listed as piccolo's THEME lists them
// (sorted by name, "(HD)" after an HD theme's, the three-chip palette
// indicator before each), and the palette they make. Themes from files,
// CUSTOM THEME and SAVE THEME stay piccolo's.

#include <cstddef>

#include "localization.h"
#include "piccoletto_settings.h"
#include "retro_ui.h"

// THEME picked: the theme, and HD FONT as the theme has it (as piccolo's
// THEME, which sets every interface value).
void piccoletto_theme_pick(PiccolettoSettings* settings, RetroUiTheme theme);

// HD FONT as it is now: set by hand (or by a pick), else the theme's.
bool piccoletto_theme_hd_font(const PiccolettoSettings* settings);

// The palette the screens are drawn with: the theme's, with HD FONT.
RetroUiPalette piccoletto_theme_palette(const PiccolettoSettings* settings);

// The built-in themes in THEME's order: by their names in the current
// language (`order`: RetroUiTheme::count of them).
void piccoletto_theme_order(const Localization* strings, RetroUiTheme* order);

// A theme's name as THEME lists it: "DOLPHIN WHITE (HD)" for an HD theme.
void piccoletto_theme_label(const Localization* strings, RetroUiTheme theme, char* out, size_t size);
