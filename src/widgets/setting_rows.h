#pragma once

// The rows SETTINGS and FIRST START share, so both look and work the same:
// a setting's label, a text field (the device's name: its hint under it),
// THEME's closed field. Retro pixels throughout.

#include <cstddef>
#include <cstdint>

#include "touch_ui.h"

constexpr float SETTING_LABEL_HEIGHT = 12.0f;   // a setting's name, above its control
constexpr float SETTING_CONTROL      = 24.0f;   // buttons, fields
constexpr float SETTING_HINT_HEIGHT  = 12.0f;   // the hint under a field

// A setting's name; returns the y under it.
float setting_label(const TouchUi* ui, float x, float y, const char* text);

// A hint under a field, dim, wrapped to `width`; returns the y under it.
float setting_hint(const TouchUi* ui, float x, float y, float width, const char* text);

struct SettingTextField
{
    const char* hint = "";             // dim while it's empty
    bool        capitals = false;      // letters typed come out in capitals (a name the pixel font shows so)
    uint32_t    max_characters = 0;    // UTF-8 characters (0: as many as the buffer holds)
    bool        select_all = false;    // a tap selects the whole text: the first key replaces it (a default)
    bool        focus = false;         // the keyboard focus goes to it now (the desktop types at once)
};

// An ImGui text field in the screen's colors, editing `text` in place. True
// when it was changed. *entered (may be nullptr): Enter ended the edit.
bool setting_text_field(const TouchUi* ui, const char* id, char* text, size_t size, const SettingTextField* options, float x,
                        float y, float width, bool* entered);

// A list's choice moved by a stepper's ◀ / ▶ (`step` -1 or 1), going round
// at either end of its `count` choices.
uint32_t setting_list_step(uint32_t current, int32_t step, uint32_t count);

// A closed list's field: the value at the left, an arrow at the right. True when tapped.
bool setting_list_field(const TouchUi* ui, const char* id, const char* value, float x, float y, float width);
