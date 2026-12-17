// FIRST START's screen (first_start_screen.h): the welcome line, SETTINGS'
// top rows (setting_rows.h, as SETTINGS draws them), the hint and START. It
// reads the settings it is given and says what was changed; the app sets it
// after the frame.

#include "first_start_screen.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"

#include "device_name.h"
#include "piccoletto_text.h"
#include "piccoletto_theme.h"
#include "pixel_font_imgui.h"
#include "setting_rows.h"
#include "theme_list.h"
#include "touch_header.h"

// Layout, in retro pixels (SETTINGS').
constexpr float MARGIN    = 8.0f;
constexpr float ROW_GAP   = 12.0f;   // between settings
constexpr float GAP       = 4.0f;
constexpr float START     = SETTING_CONTROL + 4.0f;   // START's height
constexpr float START_WIDE = 100.0f;                  // ...its width in landscape, at the column's right

FirstStartPress first_start_screen_draw(FirstStartScreen* screen, const TouchUi* ui, const Localization* strings,
                                        const PiccolettoSettings* settings, SettingsChange* change, float guide_height,
                                        bool enter_starts)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui) - guide_height;
    bool landscape = width > touch_ui_height(ui);
    FirstStartPress press = FirstStartPress::none;

    // HOME's header: the name and ROTATE, no back (nothing is behind it yet).
    touch_header_title(ui, "piccoletto");
    if (touch_header_icon(ui, "##rotate", 0, 1, PIXEL_FONT_UTF8_ROTATE))
    {
        press = FirstStartPress::rotate;
    }

    // SETTINGS' reading column: the whole width upright, a centered column in landscape.
    float x = MARGIN;
    float column = width - 2.0f * MARGIN;
    if (landscape)
    {
        column = std::floor(column * 0.6f);
        x = std::floor((width - column) * 0.5f);
    }

    // START at the bottom, the hint above it (upright) or at its left
    // (landscape): fixed, the fields scroll above them.
    char later[160];
    std::snprintf(later, sizeof(later), piccoletto_text(strings, Str::first_start_later), piccoletto_text(strings, Str::cap_settings));
    float start_y = height - MARGIN - START;
    float start_x = x;
    float start_width = column;
    float fields_bottom = 0.0f;
    if (landscape)
    {
        start_width = START_WIDE;
        start_x = x + column - START_WIDE;
        float hint_width = column - START_WIDE - 8.0f;
        float hint_height = touch_ui_text_wrapped_height(ui, hint_width, later, TouchText::normal);
        touch_ui_text_wrapped(ui, x + 2.0f, start_y + std::floor((START - hint_height) * 0.5f), hint_width, later,
                              palette->text_disabled, TouchText::normal);
        fields_bottom = start_y - GAP;
    }
    else
    {
        float hint_height = touch_ui_text_wrapped_height(ui, column, later, TouchText::normal);
        float hint_y = start_y - GAP - hint_height;
        float hint_width = touch_ui_text_width(ui, later, TouchText::normal);
        if (hint_width <= column)
        {
            touch_ui_text(ui, x + std::floor((column - hint_width) * 0.5f), hint_y, later, palette->text_disabled, TouchText::normal);
        }
        else
        {
            touch_ui_text_wrapped(ui, x, hint_y, column, later, palette->text_disabled, TouchText::normal);
        }
        fields_bottom = hint_y - GAP;
    }
    if (touch_ui_button(ui, "##first_start", start_x, start_y, start_width, START, piccoletto_text(strings, Str::first_start_start),
                        TouchButton::primary, TouchText::normal))
    {
        press = FirstStartPress::start;
    }

    // The fields, scrolled, clipped between the header and the hint.
    float list_top = touch_header_bottom(ui) + 6.0f;
    float list_height = fields_bottom - list_top;
    list_height = list_height < 0.0f ? 0.0f : list_height;
    touch_ui_push_clip(ui, 0.0f, list_top, width, list_height);
    float y = list_top + 4.0f - screen->scroll;

    if (!landscape)
    {
        // The welcome line (left out in landscape: a short screen).
        y += touch_ui_text_wrapped(ui, x + 2.0f, y, column - 2.0f, piccoletto_text(strings, Str::first_start_welcome),
                                   palette->text_highlight, TouchText::normal) + ROW_GAP;
    }

    y = setting_label(ui, x, y, piccoletto_text(strings, Str::settings_device_name));
    SettingTextField name;
    name.capitals = true;   // SETTINGS' capitals
    name.max_characters = NET_DEVICE_NAME_TYPED_MAX;
    name.select_all = true;   // the first key replaces the default
    name.focus = screen->focus_name;
    screen->focus_name = false;
    bool entered = false;
    setting_text_field(ui, "##first_start_name", screen->name, sizeof(screen->name), &name, x, y, column, &entered);
    if (entered && enter_starts)
    {
        press = FirstStartPress::start;
    }
    y += SETTING_CONTROL;
    y = setting_hint(ui, x, y, column, piccoletto_text(strings, Str::settings_device_name_hint)) + ROW_GAP;

    y = setting_label(ui, x, y, piccoletto_text(strings, Str::settings_theme));
    char theme[96];
    piccoletto_theme_label(strings, settings->theme, theme, sizeof(theme));
    if (setting_list_field(ui, "##first_start_theme", theme, x, y, column))
    {
        screen->theme_list_open = true;
        screen->theme_scroll = 0.0f;
    }
    y += SETTING_CONTROL + ROW_GAP;

    y = setting_label(ui, x, y, piccoletto_text(strings, Str::settings_hd_font));
    const char* on_off[2] = {piccoletto_text(strings, Str::value_on), piccoletto_text(strings, Str::value_off)};
    int32_t hd_font = touch_ui_choices(ui, "##first_start_hd_font", on_off, 2, piccoletto_theme_hd_font(settings) ? 0 : 1, x, y,
                                       column, SETTING_CONTROL);
    if (hd_font >= 0)
    {
        change->next.hd_font = hd_font == 0;
        change->next.hd_font_set = true;
        change->changed = true;
    }
    y += SETTING_CONTROL + ROW_GAP;

    y = setting_label(ui, x, y, piccoletto_text(strings, Str::settings_language));
    // The languages' own names stay as they are in every language.
    const char* languages[3] = {piccoletto_text(strings, Str::value_language_auto), piccoletto_text(strings, Str::value_language_en),
                                piccoletto_text(strings, Str::value_language_es)};
    int32_t language = touch_ui_choices(ui, "##first_start_language", languages, 3, static_cast<int32_t>(settings->language), x, y,
                                        column, SETTING_CONTROL);
    if (language >= 0)
    {
        change->next.language = static_cast<AppLanguage>(language);
        change->changed = true;
    }
    y += SETTING_CONTROL + 4.0f;

    // Drag anywhere else to scroll (submitted last: the controls get their taps first).
    float content = y + screen->scroll - list_top;
    float most = content > list_height ? content - list_height : 0.0f;
    bool held = false;
    touch_ui_area(ui, "##first_start_scroll", 0.0f, list_top, width, list_height, &held, TouchNav::taps_only);
    if (held)
    {
        screen->scroll -= ImGui::GetIO().MouseDelta.y / static_cast<float>(ui->scale);
    }
    if (!screen->theme_list_open)
    {
        screen->scroll -= ImGui::GetIO().MouseWheel * 16.0f;
    }
    // The gamepad's focus kept in view (a label's margin above it); START is outside the list.
    if (ui->focus != nullptr && ui->focus->has && ui->focus->y < start_y)
    {
        float top = ui->focus->y - SETTING_LABEL_HEIGHT;
        float bottom = ui->focus->y + ui->focus->height + GAP;
        if (top < list_top)
        {
            screen->scroll -= list_top - top;
        }
        else if (bottom > list_top + list_height)
        {
            screen->scroll += bottom - (list_top + list_height);
        }
    }
    screen->scroll = screen->scroll < 0.0f ? 0.0f : (screen->scroll > most ? most : screen->scroll);
    touch_ui_pop_clip();

    // ENTER anywhere else on a real keyboard is START too (the button guide's ENTER START).
    if (enter_starts && !screen->theme_list_open && !ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)))
    {
        press = FirstStartPress::start;
    }
    return press;
}

void first_start_screen_draw_theme_list(FirstStartScreen* screen, const TouchUi* ui, const Localization* strings,
                                        const PiccolettoSettings* settings, SettingsChange* change)
{
    screen->theme_list_open = theme_list_draw(ui, strings, settings, change, &screen->theme_scroll);
}
