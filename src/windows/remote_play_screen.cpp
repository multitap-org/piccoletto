// REMOTE PLAY's screen: where the picture goes and the pad under or over it
// (remote_play_screen.h). Drawing only.

#include "remote_play_screen.h"

#include <cmath>
#include <cstdio>

#include "game_pointer.h"
#include "piccoletto_text.h"
#include "stream_view.h"
#include "touch_pad.h"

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

// The layout played, or edited. No action button (its HOTKEY never did
// anything: the host has no hotkey protocol yet) and no ☰ between SELECT and
// START (Andrés, 2026-12-18): the ☰ square over the picture opens the menu.
static NavRequest draw_pad(const TouchUi* ui, const PadFrame* frame, PadLayout* layout, PadEditor* editor, bool show_touch)
{
    layout->action_label = nullptr;
    layout->menu_label = nullptr;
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
    }
    return NavRequest::none;
}

NavRequest remote_play_screen_draw(const TouchUi* ui, const Localization* strings, bool show_touch, const RemoteStream* stream,
                                  PadLayouts* layouts, PadEditor* editor, HudSquaresPlace* place, RemoteHud* hud)
{
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    // Landscape over the picture; upright under it if it fits, else over a
    // tall picture (the DS): retroui decides, the same as piccolo's on-screen pad.
    // Upright the squares have a row of their own between the two.
    PadPlacement placement = pad_layouts_place(layouts, width, height, stream->aspect, hud_squares_gap(place));
    PadLayout* layout = pad_layouts_get(layouts, placement.id);
    bool pad_shown = show_touch || editor->active;
    float px = 0.0f;
    float py = 0.0f;
    float pw = 0.0f;
    float ph = 0.0f;
    // Around the picture: the pad's background (BACKGROUND OPACITY); black with
    // no pad on the screen (a gamepad plays: Andrés, 2026-12-25), as the page.
    touch_ui_rect(ui, 0.0f, 0.0f, width, height, pad_shown ? touch_pad_background_color(&ui->palette, layout->look) : 0xFF000000u);
    if (placement.below)
    {
        pw = width;
        ph = placement.picture_height;
    }
    else
    {
        // The picture as big as it gets, the pad over it.
        fit_picture(stream->aspect, 0.0f, 0.0f, width, height, &px, &py, &pw, &ph);
    }
    HudSquaresRoom room;
    room.width = width;
    room.height = height;
    room.count = remote_hud_square_count(hud);
    room.pad_below = placement.below;
    room.picture_height = placement.picture_height;
    room.frame = &placement.frame;
    room.layout = layout;
    hud->row = hud_squares_rect(place, &room);
    hud->squares = hud_squares_shown(place, &hud->row, width);
    hud->folded = place->folded;
    // Picture < HUD card < pad.
    draw_picture(ui, strings, stream, px, py, pw, ph);
    if (!editor->active)
    {
        remote_hud_drag(hud, ui, &placement.frame, show_touch ? layout : nullptr);
        remote_hud_draw_card(hud, ui, px, py, pw, ph);
    }
    StatsHudSquaresLook look = {*editor->buttons, editor->look->smooth};
    NavRequest squares = remote_hud_draw_squares(hud, ui, &look, show_touch, !editor->active);
    // EDIT LAYOUT moves the squares as one block, as piccolo's.
    PadEditorBlock block;
    block.rect = PadExtraRect{hud->squares.x, hud->squares.y, hud->squares.width, hud->squares.height};
    editor->block = &block;
    NavRequest pad = draw_pad(ui, &placement.frame, layout, editor, show_touch);
    editor->block = nullptr;
    if (!editor->active && stream->view != nullptr)
    {
        // What is left of the picture is the game's.
        game_pointer_claim(ui, stream->view, &placement.frame, show_touch ? layout : nullptr, &hud->squares);
    }
    if (block.dx != 0.0f || block.dy != 0.0f)
    {
        float scale = static_cast<float>(ui->scale);
        hud_squares_move(place, &hud->row, block.dx / scale, block.dy / scale, width, height);
    }
    return pad != NavRequest::none ? pad : squares;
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
    game_pointer_claim(ui, stream->view, nullptr, nullptr, nullptr);   // (the page's pad is outside the canvas)
}
