// DEBUG's list of previews (debug_screen.h).

#include "debug_screen.h"

#include <cstdio>

#include "imgui.h"
#include "piccoletto_text.h"
#include "pixel_font_imgui.h"
#include "touch_header.h"

constexpr float ROW = 26.0f;
constexpr float GAP = 4.0f;

NavRequest debug_screen_draw(DebugScreen* screen, const TouchUi* ui, const Localization* strings, const char* const* names, int32_t count,
                             int32_t* picked)
{
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    bool landscape = width > height;
    NavRequest action = NavRequest::none;
    *picked = -1;

    float header_y = touch_header_y(ui);
    if (touch_ui_button(ui, "##back", TOUCH_HEADER_MARGIN - 2.0f, header_y, TOUCH_HEADER_ICON, TOUCH_HEADER_ICON,
                        PIXEL_FONT_UTF8_ARROW_LEFT, TouchButton::plain, TouchText::big))
    {
        action = NavRequest::debug;   // DEBUG again: back to SETTINGS
    }
    touch_ui_text(ui, TOUCH_HEADER_MARGIN + TOUCH_HEADER_ICON + 4.0f,
                  touch_ui_centered_text_y(ui, header_y, TOUCH_HEADER_ICON, TouchText::big),
                  piccoletto_text(strings, Str::debug_title), ui->palette.text_highlight,
                  TouchText::big);

    float list_top = touch_header_bottom(ui) + 6.0f;
    float list_height = height - list_top;
    touch_ui_push_clip(ui, 0.0f, list_top, width, list_height);
    float column = landscape ? (width - 2.0f * TOUCH_HEADER_MARGIN) * 0.6f : width - 2.0f * TOUCH_HEADER_MARGIN;
    float x = landscape ? (width - column) * 0.5f : TOUCH_HEADER_MARGIN;
    float y = list_top + 4.0f - screen->scroll;
    touch_ui_text(ui, x + 2.0f, y, piccoletto_text(strings, Str::debug_previews), ui->palette.text_disabled, TouchText::normal);
    y += 14.0f;
    for (int32_t i = 0; i < count; i++)
    {
        char id[32];
        std::snprintf(id, sizeof(id), "##debug%d", static_cast<int>(i));
        if (touch_ui_button(ui, id, x, y, column, ROW, names[i], TouchButton::card, TouchText::normal))
        {
            *picked = i;
        }
        y += ROW + GAP;
    }
    // Drag anywhere else to scroll (submitted last: the buttons get their taps first).
    float content = y + screen->scroll - list_top;
    float most = content > list_height ? content - list_height : 0.0f;
    bool held = false;
    touch_ui_area(ui, "##debug_scroll", 0.0f, list_top, width, list_height, &held, TouchNav::taps_only);
    if (held)
    {
        screen->scroll -= ImGui::GetIO().MouseDelta.y / static_cast<float>(ui->scale);
    }
    screen->scroll -= ImGui::GetIO().MouseWheel * 16.0f;
    screen->scroll = screen->scroll < 0.0f ? 0.0f : (screen->scroll > most ? most : screen->scroll);
    touch_ui_pop_clip();
    return action;
}
