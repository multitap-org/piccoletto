#pragma once

// The touch pad's layouts and EDIT LAYOUT, with the file they live in
// (settings/touch_layouts.cfg): one owner, as piccolo's widgets/onscreen_pad
// (the same retroui pad_layout calls; one library widget later). GAMEPAD and
// REMOTE PLAY draw it (gamepad_screen, remote_play_screen).
// (touch_pad.cpp; each function's comment is at its definition.)

#include <string>

#include "hud_squares.h"
#include "localization.h"
#include "pad_editor.h"
#include "pad_layouts.h"
#include "settings_file.h"

struct TouchPad
{
    PadLayouts   layouts;
    HudSquaresPlace squares;           // REMOTE PLAY's squares: where EDIT LAYOUT left them
    PadEditor    editor;
    SettingsFile file;                 // touch_layouts.cfg
    std::string  path;                 // "" = nothing is saved
    bool         unreadable = false;   // the file is there but could not be read: never saved over
    PadLook      look;                 // the opacities, every layout's (and EDIT LAYOUT's sliders')
    PadButtonsLook buttons;            // the squares' look, the same way
};

void touch_pad_init(TouchPad* pad);
void touch_pad_load(TouchPad* pad, const char* settings_folder);
void touch_pad_save(TouchPad* pad);
void touch_pad_edit_end(TouchPad* pad);
void touch_pad_set_words(TouchPad* pad, const Localization* strings);
void touch_pad_set_look(TouchPad* pad, const PadLook* look, const PadButtonsLook* buttons);
void touch_pad_reset(TouchPad* pad);
uint32_t touch_pad_background_color(const RetroUiPalette* palette, const PadLook* look);
