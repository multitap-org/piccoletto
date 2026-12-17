// THEME's list (theme_list.h).

#include "theme_list.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"

#include "piccoletto_text.h"
#include "piccoletto_theme.h"
#include "pixel_font_imgui.h"

// Retro pixels.
constexpr float MARGIN       = 8.0f;
constexpr float LABEL_HEIGHT = 12.0f;
constexpr float ROW          = 28.0f;
constexpr float GAP          = 4.0f;
constexpr float CARD_WIDTH   = 200.0f;   // the most: a readable width in landscape

float theme_list_swatches(const TouchUi* ui, RetroUiTheme theme, float x, float y, float height)
{
    // piccolo's palette indicator, drawn by retroui as the desktop's lists draw it.
    uint32_t colors[RETRO_UI_SWATCHES] = {};
    retro_ui_palette_swatches(retro_ui_theme_palette(theme), colors);
    return touch_ui_swatches(ui, x, touch_ui_centered_text_y(ui, y, height, TouchText::normal), colors, RETRO_UI_SWATCHES,
                             TouchText::normal);
}

bool theme_list_draw(const TouchUi* ui, const Localization* strings, const PiccolettoSettings* settings, SettingsChange* change,
                     float* scroll)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    int32_t count = static_cast<int32_t>(RetroUiTheme::count);
    RetroUiTheme order[static_cast<size_t>(RetroUiTheme::count)];
    piccoletto_theme_order(strings, order);
    float card_width = width - 2.0f * MARGIN;
    card_width = card_width > CARD_WIDTH ? CARD_WIDTH : card_width;
    // Fourteen rows don't fit every screen: as many as fit, scrolled by the
    // gamepad's focus (ImGui's) or a drag.
    float card_height = LABEL_HEIGHT + 8.0f + static_cast<float>(count) * (ROW + GAP) + GAP;
    float most = height - 2.0f * MARGIN;
    float shown_height = card_height > most ? most : card_height;
    float card_x = std::floor((width - card_width) * 0.5f);
    float card_y = std::floor((height - shown_height) * 0.5f);
    card_y = card_y < MARGIN ? MARGIN : card_y;
    bool open = true;

    touch_ui_begin_overlay(ui, "##theme_list_window");
    touch_ui_rect(ui, 0.0f, 0.0f, width, height, 0x80000000u);
    touch_ui_rect(ui, card_x, card_y, card_width, shown_height, palette->panel_face);
    touch_ui_text(ui, card_x + 8.0f, card_y + 6.0f, piccoletto_text(strings, Str::settings_theme), palette->text_disabled,
                  TouchText::normal);
    float list_top = card_y + LABEL_HEIGHT + 8.0f;
    float list_height = card_y + shown_height - list_top;
    float extra = card_height - shown_height;
    if (extra <= 0.0f)
    {
        *scroll = 0.0f;
    }
    // The title takes its own taps (ImGui gives a tap to the first item
    // under it): a row scrolled under it isn't picked through it.
    bool held = false;
    touch_ui_area(ui, "##theme_list_title", card_x, card_y, card_width, list_top - card_y, &held, TouchNav::taps_only);
    if (touch_ui_area(ui, "##theme_list_above", 0.0f, 0.0f, width, card_y, &held, TouchNav::taps_only))
    {
        open = false;
    }
    float card_bottom = card_y + shown_height;
    if (touch_ui_area(ui, "##theme_list_below", 0.0f, card_bottom, width, height - card_bottom, &held, TouchNav::taps_only))
    {
        open = false;   // (outside, as above: before the rows, which may scroll under both)
    }
    touch_ui_push_clip(ui, card_x, list_top, card_width, list_height);
    float y = list_top - *scroll;
    for (int32_t i = 0; i < count; i++)
    {
        RetroUiTheme theme = order[i];
        char id[32];
        std::snprintf(id, sizeof(id), "##theme_row%d", static_cast<int>(theme));
        float row_x = card_x + GAP;
        float row_width = card_width - 2.0f * GAP;
        if (touch_ui_button(ui, id, row_x, y, row_width, ROW, "", TouchButton::card, TouchText::normal))
        {
            piccoletto_theme_pick(&change->next, theme);
            change->changed = true;
            open = false;
        }
        float chips = theme_list_swatches(ui, theme, row_x + 8.0f, y, ROW);
        char label[96];
        piccoletto_theme_label(strings, theme, label, sizeof(label));
        float text_y = touch_ui_centered_text_y(ui, y, ROW, TouchText::normal);
        touch_ui_text(ui, row_x + 8.0f + chips + 6.0f, text_y, label, palette->text, TouchText::normal);
        if (theme == settings->theme)
        {
            touch_ui_outline(ui, row_x, y, row_width, ROW, 1.0f, palette->text_highlight);
            float check_width = touch_ui_text_width(ui, PIXEL_FONT_UTF8_CHECK, TouchText::normal);
            touch_ui_text(ui, row_x + row_width - 8.0f - check_width, text_y, PIXEL_FONT_UTF8_CHECK, palette->text_highlight,
                          TouchText::normal);
        }
        y += ROW + GAP;
    }
    // Then the card (a drag scrolls), then outside (close).
    touch_ui_area(ui, "##theme_list_card", card_x, card_y, card_width, shown_height, &held, TouchNav::taps_only);
    if (held)
    {
        *scroll -= ImGui::GetIO().MouseDelta.y / static_cast<float>(ui->scale);
    }
    *scroll -= ImGui::GetIO().MouseWheel * 16.0f;
    // The gamepad's focus kept in view.
    if (ui->focus != nullptr && ui->focus->has)
    {
        if (ui->focus->y < list_top)
        {
            *scroll -= list_top - ui->focus->y;
        }
        else if (ui->focus->y + ui->focus->height > list_top + list_height)
        {
            *scroll += ui->focus->y + ui->focus->height - (list_top + list_height);
        }
    }
    *scroll = *scroll < 0.0f ? 0.0f : (*scroll > extra ? (extra > 0.0f ? extra : 0.0f) : *scroll);
    touch_ui_pop_clip();
    if (touch_ui_area(ui, "##theme_list_outside", 0.0f, 0.0f, width, height, &held, TouchNav::taps_only))
    {
        open = false;
    }
    touch_ui_end_screen();
    return open;
}
