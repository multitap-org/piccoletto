// REMOTE PLAY's screen: where the picture goes and the pad under or over it
// (remote_play_screen.h). Drawing only.

#include "remote_play_screen.h"

#include <cmath>
#include <cstdio>

#include "piccoletto_text.h"
#include "pixel_font_imgui.h"
#include "port_indicators.h"
#include "quick_menu.h"
#include "stream_view.h"
#include "title_bar.h"
#include "touch_pad.h"

// The line under the picture in portrait (the port LEDs, the host, the latency), retro pixels.
constexpr float STATUS_HEIGHT = 12.0f;
constexpr float STATUS_LINE_GAP = 3.0f;   // between its two lines, when it takes two
constexpr float STATUS_LEDS_WIDTH = static_cast<float>(TITLE_BAR_PORTS) * PORT_LED_SIZE +
                                    static_cast<float>(TITLE_BAR_PORTS - 1) * PORT_LED_GAP;

// Whether the status line needs two lines (a narrow portrait screen): the
// LEDs, the host and the ping don't fit on one. Measured with the widest
// numbers the fields take, not this second's, so the line (and the pad
// under it) doesn't jump as they change.
static bool status_two_lines(const TouchUi* ui, const Localization* strings, const char* host, const PadLink* link, float width)
{
    if (link->state != LinkShown::ready || !link->streaming)
    {
        return false;
    }
    PadLink widest = *link;
    widest.ping_ms = 999;
    widest.loss = 1.0f;
    widest.fps = 999;
    widest.kbps = 99900;
    widest.delay_ms = link->delay_ms >= 0 ? 99 : -1;
    widest.lost = 0;
    widest.audio_gaps = 0;
    float needed = 4.0f + STATUS_LEDS_WIDTH + 6.0f + touch_ui_text_width(ui, host, TouchText::normal) + 12.0f +
                   title_bar_ping_width(ui, strings, &widest, true) + 4.0f;
    return needed > width;
}

// The picture's place: the stream's size and aspect until there's video.
static void draw_picture(const TouchUi* ui, const Localization* strings, const RemoteStream* stream, float x, float y, float width,
                         float height)
{
    const RetroUiPalette* palette = &ui->palette;
    touch_ui_rect(ui, x, y, width, height, palette->field_face);
    if (stream->view != nullptr && stream->shell != nullptr &&
        stream_view_draw(stream->view, ui, stream->shell, x, y, width, height))
    {
        return;
    }
    char size[48];
    std::snprintf(size, sizeof(size), "%d×%d · %s", static_cast<int>(stream->width), static_cast<int>(stream->height),
                  stream->aspect_label);
    const char* label = stream->status != nullptr ? stream->status : piccoletto_text(strings, Str::stream_game_video);
    float line = touch_ui_text_height(ui, TouchText::normal);
    float middle = y + height * 0.5f;
    touch_ui_text(ui, std::floor(x + (width - touch_ui_text_width(ui, label, TouchText::normal)) * 0.5f), std::floor(middle - line),
                  label, palette->text_disabled, TouchText::normal);
    touch_ui_text(ui, std::floor(x + (width - touch_ui_text_width(ui, size, TouchText::normal)) * 0.5f), std::floor(middle + 2.0f),
                  size, palette->text_disabled, TouchText::normal);
}

// The biggest picture of `aspect` inside the room, centered.
static void fit_picture(float aspect, float room_x, float room_y, float room_width, float room_height, float* x, float* y,
                        float* width, float* height)
{
    *width = room_width;
    *height = std::floor(room_width / aspect);
    if (*height > room_height)
    {
        *height = room_height;
        *width = std::floor(room_height * aspect);
    }
    *x = std::floor(room_x + (room_width - *width) * 0.5f);
    *y = std::floor(room_y + (room_height - *height) * 0.5f);
}

// The layout played, or edited.
static NavRequest draw_pad(const TouchUi* ui, const Localization* strings, const PadFrame* frame, PadLayout* layout, PadEditor* editor,
                           bool hotkeys, bool show_touch)
{
    layout->action_label = hotkeys ? piccoletto_text(strings, Str::pad_hotkey) : nullptr;   // (retroui's action button: piccoletto's HOTKEY)
    // retroui's menu button, between SELECT and START: the quick menu (as its arrow and holding START do).
    layout->menu_label = PIXEL_FONT_UTF8_MENU;
    if (editor->active)
    {
        return pad_editor_draw(editor, ui, frame, layout) ? NavRequest::edit_done : NavRequest::none;
    }
    if (show_touch)
    {
        // Played first, then drawn (retroui's order, as piccolo's): what is
        // held never depends on the drawing.
        pad_layout_play(ui, frame, layout);
        pad_layout_draw(ui, frame, layout);
        if (layout->menu_pressed)
        {
            return NavRequest::menu;
        }
    }
    return NavRequest::none;
}

// Over the picture: no title bar, only the quick menu's see-through arrow
// at the top right; the port LEDs and the ping in the bottom left corner.
static NavRequest draw_overlay_controls(const TouchUi* ui, const Localization* strings, int32_t port, const PadLink* link)
{
    title_bar_pad_status(ui, strings, port, link, ui->palette.text_highlight);
    return quick_menu_arrow(ui) ? NavRequest::menu : NavRequest::none;
}

NavRequest remote_play_screen_draw(const TouchUi* ui, const Localization* strings, const char* host, int32_t port, const PadLink* link,
                                  bool hotkeys, bool show_touch, const RemoteStream* stream, PadLayouts* layouts,
                                  PadEditor* editor)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    // Landscape over the picture; upright under it if it fits (with the
    // status line between), else over a tall picture (the DS): retroui
    // decides, the same as piccolo's on-screen pad.
    bool two_lines = status_two_lines(ui, strings, host, link, width);
    float line_height = touch_ui_text_height(ui, TouchText::normal);
    float status_height = two_lines ? STATUS_HEIGHT + line_height + STATUS_LINE_GAP : STATUS_HEIGHT;
    PadPlacement placement = pad_layouts_place(layouts, width, height, stream->aspect, status_height);
    PadLayout* layout = pad_layouts_get(layouts, placement.id);
    if (placement.below)
    {
        float ph = placement.picture_height;
        float pad_top = ph + status_height;
        if (show_touch || editor->active)
        {
            // The space the picture leaves empty: the pad's background (BACKGROUND OPACITY).
            touch_ui_rect(ui, 0.0f, 0.0f, width, height, touch_pad_background_color(palette, layout->look));
        }
        else
        {
            touch_ui_rect(ui, 0.0f, 0.0f, width, height, palette->button_face);
            touch_ui_rect(ui, 0.0f, 0.0f, width, pad_top, palette->panel_dark);
        }
        draw_picture(ui, strings, stream, 0.0f, 0.0f, width, ph);
        float status_y = ph + 2.0f;
        float leds = title_bar_port_leds(ui, 4.0f, status_y, port);
        touch_ui_text(ui, 4.0f + leds + 6.0f, status_y, host, palette->text_disabled, TouchText::normal);
        // The ping at the right; on a narrow screen the stream's part
        // (FPS, MBPS, DELAY...) goes to a second line.
        float ping_width = title_bar_ping_width(ui, strings, link, !two_lines);
        title_bar_ping(ui, strings, width - 4.0f - ping_width, status_y, link, !two_lines, palette->text_disabled);
        if (two_lines)
        {
            char stream_text[96];
            title_bar_stream_text(strings, link, stream_text, sizeof(stream_text));
            touch_ui_text(ui, 4.0f, status_y + line_height + STATUS_LINE_GAP, stream_text, palette->text_disabled,
                          TouchText::normal);
        }
        NavRequest action = NavRequest::none;
        if (!editor->active && quick_menu_arrow(ui))
        {
            action = NavRequest::menu;   // (over the picture's top right corner)
        }
        NavRequest pad = draw_pad(ui, strings, &placement.frame, layout, editor, hotkeys, show_touch);
        return pad != NavRequest::none ? pad : action;
    }

    // The picture as big as it gets, the pad over it.
    float px = 0.0f;
    float py = 0.0f;
    float pw = 0.0f;
    float ph = 0.0f;
    fit_picture(stream->aspect, 0.0f, 0.0f, width, height, &px, &py, &pw, &ph);
    if (show_touch || editor->active)
    {
        // Around the picture: the pad's background (BACKGROUND OPACITY).
        touch_ui_rect(ui, 0.0f, 0.0f, width, height, touch_pad_background_color(palette, layout->look));
    }
    draw_picture(ui, strings, stream, px, py, pw, ph);
    NavRequest icons = editor->active ? NavRequest::none : draw_overlay_controls(ui, strings, port, link);
    NavRequest pad = draw_pad(ui, strings, &placement.frame, layout, editor, hotkeys, show_touch);
    return pad != NavRequest::none ? pad : icons;
}

void remote_play_screen_draw_picture(const TouchUi* ui, const RemoteStream* stream)
{
    if (stream->view == nullptr || stream->shell == nullptr)
    {
        return;
    }
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    fit_picture(stream->aspect, 0.0f, 0.0f, touch_ui_width(ui), touch_ui_height(ui), &x, &y, &width, &height);
    stream_view_draw(stream->view, ui, stream->shell, x, y, width, height);
}
