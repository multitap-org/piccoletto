// GAMEPAD's screen: the pad in portrait and in landscape (gamepad_screen.h).
// Drawing only: what is held is sent by the app.

#include "gamepad_screen.h"

#include <cstdio>

#include "piccoletto_text.h"
#include "pixel_font_imgui.h"
#include "quick_menu.h"
#include "title_bar.h"
#include "touch_pad.h"

// The pad's layout (or its editor, while editing).
static NavRequest draw_pad(const TouchUi* ui, const Localization* strings, const PadFrame* frame, PadLayout* layout, PadEditor* editor,
                           bool hotkeys)
{
    layout->action_label = hotkeys ? piccoletto_text(strings, Str::pad_hotkey) : nullptr;   // (retroui's action button: piccoletto's HOTKEY)
    // retroui's menu button, between SELECT and START: the quick menu (as its arrow and holding START do).
    layout->menu_label = PIXEL_FONT_UTF8_MENU;
    if (editor->active)
    {
        return pad_editor_draw(editor, ui, frame, layout) ? NavRequest::edit_done : NavRequest::none;
    }
    // Played first, then drawn (retroui's order, as piccolo's): what is held
    // never depends on the drawing.
    pad_layout_play(ui, frame, layout);
    pad_layout_draw(ui, frame, layout);
    return layout->menu_pressed ? NavRequest::menu : NavRequest::none;
}

NavRequest gamepad_screen_draw(const TouchUi* ui, const Localization* strings, int32_t port, const PadLink* link,
                              bool hotkeys, PadLayouts* layouts, PadEditor* editor)
{
    const RetroUiPalette* palette = &ui->palette;
    bool landscape = touch_ui_width(ui) > touch_ui_height(ui);
    NavRequest action = NavRequest::none;

    if (!landscape)
    {
        PadLayout* layout = pad_layouts_get(layouts, PadLayoutId::gamepad_portrait);
        PadFrame frame = pad_frame_fit(ui, layout->width, layout->height);
        // No picture here: the whole screen is the pad's background (BACKGROUND OPACITY).
        touch_ui_rect(ui, 0.0f, 0.0f, touch_ui_width(ui), touch_ui_height(ui), touch_pad_background_color(palette, layout->look));
        if (!editor->active)
        {
            // No title bar: the quick menu's arrow (the host is in the menu).
            title_bar_pad_status(ui, strings, port, link, palette->text_highlight);
            if (quick_menu_arrow(ui))
            {
                action = NavRequest::menu;
            }
        }
        NavRequest pad = draw_pad(ui, strings, &frame, layout, editor, hotkeys);
        return pad != NavRequest::none ? pad : action;
    }

    // Landscape: the pad's background is the whole screen, the layout as big as it fits.
    PadLayout* layout = pad_layouts_get(layouts, PadLayoutId::gamepad_landscape);
    touch_ui_rect(ui, 0.0f, 0.0f, touch_ui_width(ui), touch_ui_height(ui), touch_pad_background_color(palette, layout->look));
    PadFrame frame = pad_frame_fit_bottom(ui, layout->width, layout->height);
    if (!editor->active)
    {
        // No title bar: the quick menu's arrow; the port and the ping at the bottom left.
        title_bar_pad_status(ui, strings, port, link, palette->text_highlight);
        if (quick_menu_arrow(ui))
        {
            action = NavRequest::menu;
        }
    }
    NavRequest pad = draw_pad(ui, strings, &frame, layout, editor, hotkeys);
    return pad != NavRequest::none ? pad : action;
}
