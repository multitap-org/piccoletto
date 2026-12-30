// SETTINGS' screen: one column of settings, drag to scroll, THEME's list
// (settings_screen.h). It reads the PiccolettoSettings it is given and says what
// was changed; the app sets it after the frame and saves when the screen is left.

#include "settings_screen.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"

#include "device_name.h"
#include "piccoletto_text.h"
#include "piccoletto_theme.h"
#include "picture_settings.h"
#include "pixel_font_imgui.h"
#include "setting_rows.h"
#include "shader_presets.h"
#include "side_panel.h"   // the help bar
#include "theme_list.h"
#include "touch_header.h"

// Layout, in retro pixels.
constexpr float MARGIN        = 8.0f;
constexpr float LABEL_HEIGHT  = SETTING_LABEL_HEIGHT;
constexpr float CONTROL       = SETTING_CONTROL;   // buttons, the name field
constexpr float ROW_GAP       = 12.0f;   // between settings
constexpr float GAP           = 4.0f;

// The settings with a help, where they were drawn this frame (screen's retro pixels).
struct HelpRow
{
    float bottom = 0.0f;
    Str   name = Str::settings_title;
    Str   help = Str::settings_title;
};

constexpr int32_t HELP_ROWS_MAX = 12;

struct HelpRows
{
    HelpRow rows[HELP_ROWS_MAX];
    int32_t count = 0;
};

constexpr float ROW_HEIGHT = LABEL_HEIGHT + CONTROL;   // a setting with its name

// The setting drawn just above `bottom` has a help.
static void add_help(HelpRows* rows, float bottom, Str name, Str help)
{
    if (rows->count < HELP_ROWS_MAX)
    {
        rows->rows[rows->count] = {bottom, name, help};
        rows->count++;
    }
}

// The one at `y`, -1: none.
static int32_t help_row_at(const HelpRows* rows, float y)
{
    for (int32_t i = 0; i < rows->count; i++)
    {
        if (y >= rows->rows[i].bottom - ROW_HEIGHT && y < rows->rows[i].bottom)
        {
            return i;
        }
    }
    return -1;
}

// Which setting the bar explains: the one pressed or that the mouse moved to,
// or the keys' when their focus moves.
static void pick_help(SettingsScreen* screen, const TouchUi* ui, const HelpRows* rows, float list_top, float list_bottom)
{
    const ImGuiIO* io = &ImGui::GetIO();
    float mouse_y = io->MousePos.y / static_cast<float>(ui->scale);
    bool moved = !io->MouseDown[0] && (io->MouseDelta.x != 0.0f || io->MouseDelta.y != 0.0f);   // (a drag scrolls)
    if ((moved || ImGui::IsMouseClicked(ImGuiMouseButton_Left)) && mouse_y >= list_top && mouse_y < list_bottom)
    {
        screen->help_row = help_row_at(rows, mouse_y);
    }
    bool focused = ui->focus != nullptr && ui->focus->has;
    int32_t focus_row = focused ? help_row_at(rows, ui->focus->y) : -1;
    if (focus_row != screen->focus_row)
    {
        screen->focus_row = focus_row;
        screen->help_row = focus_row;
    }
}

// A setting's name; returns the y under it.
static float label(const TouchUi* ui, float x, float y, const char* text)
{
    return setting_label(ui, x, y, text);
}

// A text field (setting_rows.h's) as SETTINGS has them: true when changed.
static bool text_field(const TouchUi* ui, const char* id, const char* hint, char* text, size_t size, bool capitals,
                       uint32_t max_characters, float x, float y, float width)
{
    SettingTextField options;
    options.hint = hint;
    options.capitals = capitals;
    options.max_characters = max_characters;
    return setting_text_field(ui, id, text, size, &options, x, y, width, nullptr);
}

// A paired host in PAIRED DEVICES, as piccolo's NETWORK rows (without what
// is granted here, always nothing on a phone, nor CONNECT: that is HOME):
// its name and kind, FORGET at the right, then PERMISSIONS GRANTED ON <NAME>
// and what it lets this phone use. As tall as its text. Returns the y under it.
static float draw_paired_row(SettingsScreen* screen, const TouchUi* ui, const Localization* strings, const SettingsPairedRow* row,
                             int32_t index, float x, float y, float width, int32_t* forget)
{
    const RetroUiPalette* palette = &ui->palette;
    constexpr float TOP = CONTROL + 4.0f;   // the name's band, FORGET in it
    constexpr float PADDING = 10.0f;
    float forget_width = 56.0f;
    float text_width = width - 2.0f * PADDING;
    char granted_on[160];
    std::snprintf(granted_on, sizeof(granted_on), piccoletto_text(strings, Str::pair_granted_on), row->name);
    // A device paired through its own beacon: a link by its name; a tap shows
    // the URL under the row (a phone has no hover for a tooltip).
    bool has_beacon = row->beacon[0] != '\0';
    bool beacon_open = has_beacon && screen->beacon_shown == index;
    float height = TOP + touch_ui_text_wrapped_height(ui, text_width, granted_on, TouchText::normal) + 2.0f +
                   touch_ui_text_wrapped_height(ui, text_width, row->granted, TouchText::normal) + 6.0f;
    if (beacon_open)
    {
        height += touch_ui_text_wrapped_height(ui, text_width, row->beacon, TouchText::normal) + 4.0f;
    }
    touch_ui_rect(ui, x, y, width, height, palette->panel_face);

    float text_y = touch_ui_centered_text_y(ui, y, TOP, TouchText::normal);
    float name_width = touch_ui_text(ui, x + PADDING, text_y, row->name, palette->text_highlight, TouchText::normal);
    float kind_width = touch_ui_text(ui, x + PADDING + name_width + 8.0f, text_y, row->kind, palette->text_disabled, TouchText::normal);
    if (has_beacon)
    {
        // The pixel font's link (retroui's PIXEL_FONT_UTF8_LINK), in a tap
        // area a finger can hit (the glyph is 5 retro pixels wide).
        constexpr float LINK_TAP = 24.0f;
        float link_x = x + PADDING + name_width + 8.0f + kind_width + 8.0f;
        float link_width = touch_ui_text_width(ui, PIXEL_FONT_UTF8_LINK, TouchText::normal);
        char link_id[32];
        std::snprintf(link_id, sizeof(link_id), "##beacon%d", static_cast<int>(index));
        bool held = false;
        float tap_x = link_x - std::floor((LINK_TAP - link_width) * 0.5f);
        if (touch_ui_area(ui, link_id, tap_x, y, LINK_TAP, TOP, &held, TouchNav::reachable))
        {
            screen->beacon_shown = beacon_open ? -1 : index;
        }
        touch_ui_text(ui, link_x, text_y, PIXEL_FONT_UTF8_LINK, beacon_open || held ? palette->text_highlight : palette->text,
                      TouchText::normal);
    }
    char forget_id[32];
    std::snprintf(forget_id, sizeof(forget_id), "##forget%d", static_cast<int>(index));
    if (touch_ui_button(ui, forget_id, x + width - forget_width - 2.0f, y + 2.0f, forget_width, CONTROL,
                        piccoletto_text(strings, Str::settings_forget), TouchButton::normal, TouchText::normal))
    {
        *forget = index;
    }

    float line = y + TOP;
    line += touch_ui_text_wrapped(ui, x + PADDING, line, text_width, granted_on, palette->text_disabled, TouchText::normal) + 2.0f;
    line += touch_ui_text_wrapped(ui, x + PADDING, line, text_width, row->granted, palette->text, TouchText::normal);
    if (beacon_open)
    {
        touch_ui_text_wrapped(ui, x + PADDING, line + 4.0f, text_width, row->beacon, palette->text_highlight, TouchText::normal);
    }
    return y + height + GAP;
}

NavRequest settings_screen_draw(SettingsScreen* screen, const TouchUi* ui, const Localization* strings,
                                const PiccolettoSettings* settings, SettingsChange* change, const char* version,
                                const SettingsPairedRow* paired, int32_t paired_count, int32_t* forget)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    bool landscape = width > height;
    NavRequest action = NavRequest::none;
    *forget = -1;

    // The fixed header.
    // retroui's touch header (piccolo's phone screens use it too): back, the
    // name after it, rotate at the right.
    float header_y = touch_header_y(ui);
    if (touch_header_back(ui))
    {
        action = NavRequest::home;
    }
    touch_ui_text(ui, TOUCH_HEADER_MARGIN + TOUCH_HEADER_ICON + 4.0f,
                  touch_ui_centered_text_y(ui, header_y, TOUCH_HEADER_ICON, TouchText::big),
                  piccoletto_text(strings, Str::settings_title), palette->text_highlight, TouchText::big);
    if (touch_header_icon(ui, "##rotate", 0, 1, PIXEL_FONT_UTF8_ROTATE))
    {
        action = NavRequest::rotate;
    }

    // The list, scrolled, clipped under the header.
    float list_top = touch_header_bottom(ui) + 6.0f;
    float help_height = side_panel_help_bar_height(ui, width);
    float list_height = height - list_top - help_height;
    touch_ui_push_clip(ui, 0.0f, list_top, width, list_height);
    float x = MARGIN;
    float column = landscape ? (width - 2.0f * MARGIN) * 0.6f : width - 2.0f * MARGIN;
    if (landscape)
    {
        x = std::floor((width - column) * 0.5f);   // a readable width, centered
    }
    float y = list_top + 4.0f - screen->scroll;
    HelpRows help;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_device_name));
    // Typed names have one limit everywhere (NET_DEVICE_NAME_TYPED_MAX characters).
    if (text_field(ui, "##phone_name", "", change->next.phone_name, sizeof(change->next.phone_name), true,
                   NET_DEVICE_NAME_TYPED_MAX, x, y, column))
    {
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_device_name, Str::settings_device_name_hint);
    y += ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_user_name));
    if (text_field(ui, "##user_name", "", change->next.user_name, sizeof(change->next.user_name), false,
                   NET_DEVICE_NAME_TYPED_MAX, x, y, column))
    {
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_user_name, Str::settings_user_name_hint);
    y += ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_theme));
    // Fourteen themes don't fit a row of buttons: a field that opens a list.
    char theme[96];
    piccoletto_theme_label(strings, settings->theme, theme, sizeof(theme));
    if (setting_list_field(ui, "##theme", theme, x, y, column))
    {
        screen->theme_list_open = true;
        screen->theme_scroll = 0.0f;
    }
    y += CONTROL + ROW_GAP;

    // HD FONT, its own row under THEME as in piccolo's INTERFACE: an HD
    // theme turns it on when picked; it can still be changed by hand.
    y = label(ui, x, y, piccoletto_text(strings, Str::settings_hd_font));
    const char* hd_on_off[2] = {piccoletto_text(strings, Str::value_on), piccoletto_text(strings, Str::value_off)};
    int32_t hd_font = touch_ui_choices(ui, "##hd_font", hd_on_off, 2, piccoletto_theme_hd_font(settings) ? 0 : 1, x, y, column, CONTROL);
    if (hd_font >= 0)
    {
        change->next.hd_font = hd_font == 0;
        change->next.hd_font_set = true;
        change->changed = true;
    }
    y += CONTROL + ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_language));
    // The languages' own names stay as they are in every language (the .po leaves them).
    const char* languages[3] = {piccoletto_text(strings, Str::value_language_auto), piccoletto_text(strings, Str::value_language_en),
                                piccoletto_text(strings, Str::value_language_es)};
    int32_t language = touch_ui_choices(ui, "##language", languages, 3, static_cast<int32_t>(settings->language), x, y, column, CONTROL);
    if (language >= 0)
    {
        change->next.language = static_cast<AppLanguage>(language);
        change->changed = true;
    }
    y += CONTROL + ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_vibrate));
    const char* on_off[2] = {piccoletto_text(strings, Str::value_on), piccoletto_text(strings, Str::value_off)};
    int32_t vibrate = touch_ui_choices(ui, "##vibrate", on_off, 2, settings->vibrate ? 0 : 1, x, y, column, CONTROL);
    if (vibrate >= 0)
    {
        change->next.vibrate = vibrate == 0;
        change->changed = true;
    }
    y += CONTROL + ROW_GAP;

    // The touch pad's four opacities (piccolo's INPUT > ON-SCREEN GAMEPAD):
    // the theme's until one is changed here or in EDIT LAYOUT.
    static const Str OPACITY_LABELS[4] = {Str::settings_pad_fill, Str::settings_pad_border, Str::settings_pad_labels,
                                          Str::settings_pad_background};
    const int32_t* current[4] = {&settings->pad_fill, &settings->pad_border, &settings->pad_labels, &settings->pad_background};
    int32_t* next[4] = {&change->next.pad_fill, &change->next.pad_border, &change->next.pad_labels, &change->next.pad_background};
    for (int32_t i = 0; i < 4; i++)
    {
        y = label(ui, x, y, piccoletto_text(strings, OPACITY_LABELS[i]));
        char percent[16];
        std::snprintf(percent, sizeof(percent), "%d%%", static_cast<int>(*current[i]));
        char id[24];
        std::snprintf(id, sizeof(id), "##opacity%d", static_cast<int>(i));
        int32_t opacity = touch_ui_stepper(ui, id, percent, x, y, column, CONTROL);
        if (opacity != 0)
        {
            int32_t value = *current[i] + opacity * PAD_OPACITY_STEP;
            *next[i] = value < 0 ? 0 : (value > 100 ? 100 : value);
            change->next.pad_look_set = true;   // from now on these win for every theme
            change->changed = true;
        }
        y += CONTROL + ROW_GAP;
    }

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_pacing));
    const char* pacings[3] = {piccoletto_text(strings, Str::pacing_latency), piccoletto_text(strings, Str::pacing_balanced),
                              piccoletto_text(strings, Str::pacing_smooth)};
    int32_t pacing = touch_ui_choices(ui, "##pacing", pacings, 3, static_cast<int32_t>(settings->pacing), x, y, column, CONTROL);
    if (pacing >= 0)
    {
        change->next.pacing = static_cast<StreamPacing>(pacing);
        change->changed = true;
    }
    y += CONTROL + ROW_GAP;

    // The HUD card: piccolo's STATISTICS, and its POSITION while there is one.
    y = label(ui, x, y, piccoletto_text(strings, Str::settings_statistics));
    int32_t statistics = touch_ui_stepper(ui, "##statistics", piccoletto_statistics_label(strings, settings->statistics), x, y,
                                          column, CONTROL, TouchStep::list);
    if (statistics != 0)
    {
        piccoletto_settings_set_statistics(&change->next, setting_list_step(settings->statistics, statistics, STATISTICS_COUNT));
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_statistics, Str::settings_statistics_help);
    y += ROW_GAP;
    if (settings->statistics != STATISTICS_OFF)
    {
        y = label(ui, x, y, piccoletto_text(strings, Str::settings_statistics_position));
        int32_t corner = touch_ui_stepper(ui, "##statistics_position",
                                          piccoletto_statistics_position_label(strings, settings->statistics_position), x, y, column,
                                          CONTROL, TouchStep::list);
        if (corner != 0)
        {
            change->next.statistics_position = setting_list_step(settings->statistics_position, corner, STATISTICS_POSITION_COUNT);
            change->changed = true;
        }
        y += CONTROL + ROW_GAP;
    }

    // The picture: piccolo's SCALING, MAX OFFSCREEN, FILTER and COLOR PROFILE
    // (frontends-common's picture_settings.h), lists with ◀ / ▶, the percent
    // with - / +. Applied by REMOTE PLAY's picture (stream_view.h).
    y = label(ui, x, y, piccoletto_text(strings, Str::settings_scaling));
    int32_t scaling = touch_ui_stepper(ui, "##scaling", piccoletto_scaling_label(strings, settings->scaling), x, y, column, CONTROL,
                                       TouchStep::list);
    if (scaling != 0)
    {
        change->next.scaling = setting_list_step(settings->scaling, scaling, PICTURE_SCALING_COUNT);
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_scaling, Str::settings_scaling_help);
    y += ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_max_offscreen));
    char offscreen[16];
    piccoletto_offscreen_label(settings->max_offscreen, offscreen, sizeof(offscreen));
    int32_t offscreen_step = touch_ui_stepper(ui, "##max_offscreen", offscreen, x, y, column, CONTROL);
    if (offscreen_step != 0)
    {
        change->next.max_offscreen = piccoletto_settings_step_offscreen(settings->max_offscreen, offscreen_step);
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_max_offscreen, Str::settings_max_offscreen_help);
    y += ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_filter));
    int32_t filter = touch_ui_stepper(ui, "##filter", piccoletto_filter_label(strings, settings->filter), x, y, column, CONTROL,
                                      TouchStep::list);
    if (filter != 0)
    {
        change->next.filter = setting_list_step(settings->filter, filter, PICTURE_FILTER_COUNT);
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_filter, Str::settings_filter_help);
    y += ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_color_profile));
    int32_t profile = touch_ui_stepper(ui, "##color_profile", piccoletto_color_profile_label(strings, settings->color_profile), x, y,
                                       column, CONTROL, TouchStep::list);
    if (profile != 0)
    {
        change->next.color_profile = setting_list_step(settings->color_profile, profile, PICTURE_COLOR_PROFILE_COUNT);
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_color_profile, Str::settings_color_profile_help);
    y += ROW_GAP;

    // Lightest first; ◀ / ▶ step through them (a list: arrows, Andrés 2026-12-18).
    y = label(ui, x, y, piccoletto_text(strings, Str::settings_shader));
    int32_t shader = touch_ui_stepper(ui, "##shader", piccoletto_shader_label(strings, settings->shader_gl, settings->shader), x,
                                      y, column, CONTROL, TouchStep::list);
    if (shader != 0)
    {
        int32_t count = shader_preset_count(settings->shader_gl);
        change->next.shader = (settings->shader + count + shader) % count;
        change->changed = true;
    }
    y += CONTROL;
    add_help(&help, y, Str::settings_shader, Str::shader_replaces_filter);
    y += ROW_GAP;

    // ENTER A CODE and GENERATE PAIRING CODE go through it (a link's own wins);
    // empty is the default one. A paired host keeps the beacon it was paired on.
    y = label(ui, x, y, piccoletto_text(strings, Str::settings_beacon));
    if (text_field(ui, "##beacon", piccoletto_text(strings, Str::settings_beacon_default), change->next.beacon, sizeof(change->next.beacon), false,
                   0, x, y, column))
    {
        change->changed = true;
    }
    y += CONTROL + ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_paired));
    if (paired_count == 0)
    {
        // NO PAIRED DEVICES and PAIR, which opens PAIR (the owner's, u14 c17).
        y += touch_ui_text_wrapped(ui, x + 2.0f, y, column - 2.0f, piccoletto_text(strings, Str::settings_no_paired), palette->text,
                                   TouchText::normal) + GAP;
        if (touch_ui_button(ui, "##pair", x, y, column, CONTROL, piccoletto_text(strings, Str::pair_button), TouchButton::normal,
                            TouchText::normal))
        {
            action = NavRequest::pair;
        }
        y += CONTROL + GAP;
    }
    for (int32_t i = 0; i < paired_count; i++)
    {
        y = draw_paired_row(screen, ui, strings, &paired[i], i, x, y, column, forget);
    }
    y += ROW_GAP - GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_about));
    char about[96];
    std::snprintf(about, sizeof(about), piccoletto_text(strings, Str::settings_version), version);
    touch_ui_text_fit(ui, x + 2.0f, y, column - 2.0f, about, palette->text, TouchText::normal);   // a long build name: cut with "…"
    y += LABEL_HEIGHT;
    touch_ui_text(ui, x + 2.0f, y, piccoletto_text(strings, Str::settings_about_line), palette->text_disabled, TouchText::normal);
    y += LABEL_HEIGHT + GAP;
    // Every screen and card with example data (as piccolo's MENU > DEBUG).
    if (touch_ui_button(ui, "##debug", x, y, column, CONTROL, piccoletto_text(strings, Str::debug_title), TouchButton::normal,
                        TouchText::normal))
    {
        action = NavRequest::debug;
    }
    y += CONTROL + ROW_GAP;

    // Drag anywhere else to scroll (submitted last: the controls get their taps first).
    float content = y + screen->scroll - list_top;
    float most = content > list_height ? content - list_height : 0.0f;
    bool held = false;
    touch_ui_area(ui, "##settings_scroll", 0.0f, list_top, width, list_height, &held, TouchNav::taps_only);
    if (held)
    {
        screen->scroll -= ImGui::GetIO().MouseDelta.y / static_cast<float>(ui->scale);
    }
    if (!screen->theme_list_open)
    {
        // (The wheel under the open THEME list is the list's, not the page's.)
        screen->scroll -= ImGui::GetIO().MouseWheel * 16.0f;
    }
    // The gamepad's focus kept in view (a margin of a label above it).
    if (ui->focus != nullptr && ui->focus->has)
    {
        float top = ui->focus->y - LABEL_HEIGHT;
        float bottom = ui->focus->y + ui->focus->height + ROW_GAP;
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
    pick_help(screen, ui, &help, list_top, list_top + list_height);
    const HelpRow* row = screen->help_row >= 0 && screen->help_row < help.count ? &help.rows[screen->help_row] : nullptr;
    side_panel_help_bar_draw(ui, 0.0f, list_top + list_height, width, help_height,
                             row != nullptr ? piccoletto_text(strings, row->name) : nullptr,
                             row != nullptr ? piccoletto_text(strings, row->help) : nullptr, false, false);
    return action;
}

void settings_screen_draw_theme_list(SettingsScreen* screen, const TouchUi* ui, const Localization* strings,
                                     const PiccolettoSettings* settings, SettingsChange* change)
{
    screen->theme_list_open = theme_list_draw(ui, strings, settings, change, &screen->theme_scroll);
}
