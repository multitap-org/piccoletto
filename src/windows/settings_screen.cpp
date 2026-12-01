// SETTINGS' screen: one column of settings, drag to scroll, THEME's list
// (settings_screen.h). It reads the PiccolettoSettings it is given and says what
// was changed; the app sets it after the frame and saves when the screen is left.

#include "settings_screen.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"

#include "piccoletto_text.h"
#include "pixel_font_imgui.h"
#include "touch_header.h"
#include "shader_presets.h"

// Layout, in retro pixels.
constexpr float MARGIN        = 8.0f;
constexpr float LABEL_HEIGHT  = 12.0f;   // a setting's name, above its control
constexpr float CONTROL       = 24.0f;   // buttons, the name field
constexpr float ROW_GAP       = 12.0f;   // between settings
constexpr float GAP           = 4.0f;

// A setting's name; returns the y under it.
static float label(const TouchUi* ui, float x, float y, const char* text)
{
    touch_ui_text(ui, x + 2.0f, y, text, ui->palette.text_disabled, TouchText::normal);
    return y + LABEL_HEIGHT;
}

// A text field (ImGui's) in the screen's colors, `hint` dim while it is empty;
// true when it was changed.
static bool text_field(const TouchUi* ui, const char* id, const char* hint, char* text, size_t size, bool capitals, float x,
                       float y, float width)
{
    const RetroUiPalette* palette = &ui->palette;
    touch_ui_rect(ui, x, y, width, CONTROL, palette->field_face);
    float scale = static_cast<float>(ui->scale);
    float text_y = touch_ui_centered_text_y(ui, y, CONTROL, TouchText::normal);
    ImGui::SetCursorScreenPos(ImVec2(std::floor((x + 6.0f) * scale), std::floor(text_y * scale)));
    ImGui::PushFont(ui->font, touch_ui_imgui_font_size(ui, TouchText::normal));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, retro_ui_color_vec4(palette->text_disabled));   // the hint
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::SetNextItemWidth(std::floor((width - 12.0f) * scale));
    bool changed = ImGui::InputTextWithHint(id, hint, text, size, capitals ? ImGuiInputTextFlags_CharsUppercase : ImGuiInputTextFlags_None);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    ImGui::PopFont();
    return changed;
}

// A combo's closed field: the value at the left, an arrow at the right. True when tapped.
static bool theme_field(const TouchUi* ui, const char* value, float x, float y, float width)
{
    const RetroUiPalette* palette = &ui->palette;
    bool held = false;
    bool tapped = touch_ui_area(ui, "##theme", x, y, width, CONTROL, &held, TouchNav::reachable);
    touch_ui_rect(ui, x, y, width, CONTROL, held ? palette->highlight : palette->field_face);
    float text_y = touch_ui_centered_text_y(ui, y, CONTROL, TouchText::normal);
    touch_ui_text(ui, x + 6.0f, text_y, value, palette->field_text, TouchText::normal);
    float arrow_width = touch_ui_text_width(ui, PIXEL_FONT_UTF8_ARROW_DOWN, TouchText::normal);
    touch_ui_text(ui, x + width - 8.0f - arrow_width, text_y, PIXEL_FONT_UTF8_ARROW_DOWN, palette->field_text,
                  TouchText::normal);
    return tapped;
}

// A paired host in PAIRED DEVICES, as piccolo's NETWORK rows (without what
// is granted here, always nothing on a phone, nor CONNECT: that is HOME):
// its name and kind, FORGET at the right, then PERMISSIONS GRANTED ON <NAME>
// and what it lets this phone use. As tall as its text. Returns the y under it.
// A link glyph (two linked rings) in a `size` square: the pixel font has none.
static void draw_link_glyph(const TouchUi* ui, float x, float y, float size, uint32_t color)
{
    float ring = std::floor(size * 0.45f);
    float line = 2.0f;
    float left_x = x + 1.0f;
    float left_y = y + size - ring - 1.0f;
    float right_x = x + size - ring - 1.0f;
    float right_y = y + 1.0f;
    float rings[2][2] = {{left_x, left_y}, {right_x, right_y}};
    for (int32_t i = 0; i < 2; i++)
    {
        float rx = rings[i][0];
        float ry = rings[i][1];
        touch_ui_rect(ui, rx, ry, ring, line, color);
        touch_ui_rect(ui, rx, ry + ring - line, ring, line, color);
        touch_ui_rect(ui, rx, ry, line, ring, color);
        touch_ui_rect(ui, rx + ring - line, ry, line, ring, color);
    }
    // The bar that links them, corner to corner.
    for (float step = 0.0f; step < size - 2.0f * ring + ring; step += 1.0f)
    {
        touch_ui_rect(ui, left_x + ring * 0.5f + step * 0.5f, left_y + ring * 0.5f - step * 0.5f, line, line, color);
    }
}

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
        constexpr float LINK = 16.0f;
        float link_x = x + PADDING + name_width + 8.0f + kind_width + 8.0f;
        float link_y = y + (TOP - LINK) * 0.5f;
        char link_id[32];
        std::snprintf(link_id, sizeof(link_id), "##beacon%d", static_cast<int>(index));
        bool held = false;
        if (touch_ui_area(ui, link_id, link_x - 4.0f, y, LINK + 8.0f, TOP, &held, TouchNav::reachable))
        {
            screen->beacon_shown = beacon_open ? -1 : index;
        }
        draw_link_glyph(ui, link_x, link_y, LINK, beacon_open || held ? palette->text_highlight : palette->text);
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
    float list_height = height - list_top;
    touch_ui_push_clip(ui, 0.0f, list_top, width, list_height);
    float x = MARGIN;
    float column = landscape ? (width - 2.0f * MARGIN) * 0.6f : width - 2.0f * MARGIN;
    if (landscape)
    {
        x = std::floor((width - column) * 0.5f);   // a readable width, centered
    }
    float y = list_top + 4.0f - screen->scroll;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_device_name));
    if (text_field(ui, "##phone_name", "", change->next.phone_name, sizeof(change->next.phone_name), true, x, y, column))
    {
        change->changed = true;
    }
    y += CONTROL + ROW_GAP;

    y = label(ui, x, y, piccoletto_text(strings, Str::settings_theme));
    // Eight themes don't fit a row of buttons: a field that opens a list.
    if (theme_field(ui, piccoletto_theme_name(strings, settings->theme), x, y, column))
    {
        screen->theme_list_open = true;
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
        const char* opacity_steps[3] = {"-", percent, "+"};
        char id[24];
        std::snprintf(id, sizeof(id), "##opacity%d", static_cast<int>(i));
        int32_t opacity = touch_ui_choices(ui, id, opacity_steps, 3, 1, x, y, column, CONTROL);
        if (opacity == 0 || opacity == 2)
        {
            int32_t value = *current[i] + (opacity == 0 ? -PAD_OPACITY_STEP : PAD_OPACITY_STEP);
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

    // Lightest first; - / + step through them.
    y = label(ui, x, y, piccoletto_text(strings, Str::settings_shader));
    const char* shader_steps[3] = {"-", piccoletto_shader_label(strings, settings->shader_gl, settings->shader), "+"};
    int32_t shader = touch_ui_choices(ui, "##shader", shader_steps, 3, 1, x, y, column, CONTROL);
    if (shader == 0 || shader == 2)
    {
        int32_t count = shader_preset_count(settings->shader_gl);
        change->next.shader = (settings->shader + (shader == 0 ? count - 1 : 1)) % count;
        change->changed = true;
    }
    y += CONTROL + ROW_GAP;

    // ENTER A CODE and GENERATE PAIRING CODE go through it (a link's own wins);
    // empty is the default one. A paired host keeps the beacon it was paired on.
    y = label(ui, x, y, piccoletto_text(strings, Str::settings_beacon));
    if (text_field(ui, "##beacon", piccoletto_text(strings, Str::settings_beacon_default), change->next.beacon, sizeof(change->next.beacon), false, x, y, column))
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
    touch_ui_text(ui, x + 2.0f, y, about, palette->text, TouchText::normal);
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
    return action;
}

void settings_screen_draw_theme_list(SettingsScreen* screen, const TouchUi* ui, const Localization* strings,
                                     const PiccolettoSettings* settings, SettingsChange* change)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    constexpr float ROW = CONTROL + 4.0f;
    int32_t count = static_cast<int32_t>(RetroUiTheme::count);
    float card_width = width - 2.0f * MARGIN;
    if (card_width > 200.0f)
    {
        card_width = 200.0f;   // a readable width in landscape
    }
    float card_height = LABEL_HEIGHT + 8.0f + static_cast<float>(count) * (ROW + GAP) + GAP;
    float card_x = std::floor((width - card_width) * 0.5f);
    float card_y = std::floor((height - card_height) * 0.5f);
    if (card_y < MARGIN)
    {
        card_y = MARGIN;
    }

    touch_ui_begin_overlay(ui, "##theme_list_window");
    touch_ui_rect(ui, 0.0f, 0.0f, width, height, 0x80000000u);
    touch_ui_rect(ui, card_x, card_y, card_width, card_height, palette->panel_face);
    touch_ui_text(ui, card_x + 8.0f, card_y + 6.0f, piccoletto_text(strings, Str::settings_theme), palette->text_disabled,
                  TouchText::normal);
    float y = card_y + LABEL_HEIGHT + 8.0f;
    for (int32_t i = 0; i < count; i++)
    {
        RetroUiTheme theme = static_cast<RetroUiTheme>(i);
        char id[32];
        std::snprintf(id, sizeof(id), "##theme_row%d", static_cast<int>(i));
        float row_x = card_x + GAP;
        float row_width = card_width - 2.0f * GAP;
        if (touch_ui_button(ui, id, row_x, y, row_width, ROW, piccoletto_theme_name(strings, theme), TouchButton::card, TouchText::normal))
        {
            change->next.theme = theme;
            change->changed = true;
            screen->theme_list_open = false;
        }
        if (theme == settings->theme)
        {
            touch_ui_outline(ui, row_x, y, row_width, ROW, 1.0f, palette->text_highlight);
            float check_width = touch_ui_text_width(ui, PIXEL_FONT_UTF8_CHECK, TouchText::normal);
            touch_ui_text(ui, row_x + row_width - 8.0f - check_width, touch_ui_centered_text_y(ui, y, ROW, TouchText::normal),
                          PIXEL_FONT_UTF8_CHECK, palette->text_highlight, TouchText::normal);
        }
        y += ROW + GAP;
    }
    // ImGui gives a tap to the first item under it: the rows, then the card (nothing), then outside (close).
    bool held = false;
    touch_ui_area(ui, "##theme_list_card", card_x, card_y, card_width, card_height, &held, TouchNav::taps_only);
    if (touch_ui_area(ui, "##theme_list_outside", 0.0f, 0.0f, width, height, &held, TouchNav::taps_only))
    {
        screen->theme_list_open = false;
    }
    touch_ui_end_screen();
}
