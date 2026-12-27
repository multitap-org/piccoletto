// A finger or the mouse on REMOTE PLAY's picture, for the game (game_pointer.h).

#include "game_pointer.h"

#include <algorithm>

#include "imgui.h"
#include "net_input.h"
#include "pad_layout.h"
#include "stats_hud.h"
#include "stream_view.h"
#include "touch_fingers.h"
#include "touch_ui.h"

// TouchFinger::owner, compared by address.
static const char OWNER[] = "game";

// On what is shown of it (window pixels; `scale` of them per retro pixel).
static bool on_picture(const StreamView* view, float scale, float x, float y)
{
    return view->drawn && x >= view->frame_x && y >= view->frame_y && x < view->frame_x + view->frame_width &&
           y < view->frame_y + view->frame_height && x >= view->shown_x * scale && y >= view->shown_y * scale &&
           x < (view->shown_x + view->shown_width) * scale && y < (view->shown_y + view->shown_height) * scale;
}

// Dragged out of the picture: its edge.
static int16_t across(float at, float start, float size)
{
    return static_cast<int16_t>(std::clamp((at - start) / size * 2.0f - 1.0f, -1.0f, 1.0f) * 32767.0f);
}

static void place(const StreamView* view, float x, float y, NetPointerState* state)
{
    state->on = true;
    state->x = across(x, view->frame_x, view->frame_width);
    state->y = across(y, view->frame_y, view->frame_height);
}

static uint16_t button_bit(NetPointerButton button)
{
    return static_cast<uint16_t>(1u << static_cast<uint32_t>(button));
}

// A finger that lands this near a pad part (retro pixels) may still slide onto
// it, as before: it isn't the game's.
constexpr float NEAR_PART = 8.0f;

static bool near_pad(const PadFrame* frame, const PadLayout* layout, float x, float y)
{
    return layout != nullptr &&
           (pad_layout_part_at(frame, layout, x, y) || pad_layout_part_at(frame, layout, x - NEAR_PART, y) ||
            pad_layout_part_at(frame, layout, x + NEAR_PART, y) || pad_layout_part_at(frame, layout, x, y - NEAR_PART) ||
            pad_layout_part_at(frame, layout, x, y + NEAR_PART));
}

void game_pointer_claim(const TouchUi* ui, const StreamView* view, const PadFrame* frame, const PadLayout* layout,
                        const StatsHudRect* squares)
{
    float scale = static_cast<float>(ui->scale);
    int32_t count = ui->fingers != nullptr ? ui->fingers->count : 0;
    for (int32_t i = 0; i < count; i++)
    {
        TouchFinger* finger = &ui->fingers->fingers[i];
        float x = finger->x / scale;
        float y = finger->y / scale;
        bool on_squares = squares != nullptr && x >= squares->x && y >= squares->y && x < squares->x + squares->width &&
                          y < squares->y + squares->height;
        if (finger->began && finger->owner == nullptr && !on_squares && !near_pad(frame, layout, x, y) &&
            on_picture(view, scale, finger->x, finger->y))
        {
            finger->owner = OWNER;
        }
    }
}

// The mouse over the picture: where it is once it joined, and its other
// buttons (the left one is a finger, above).
static void read_mouse(GamePointer* pointer, const TouchUi* ui, const StreamView* view, NetPointerState* state)
{
    const ImGuiIO& io = ImGui::GetIO();
    if (io.MouseSource != ImGuiMouseSource_Mouse || !ImGui::IsMousePosValid() ||
        !on_picture(view, static_cast<float>(ui->scale), io.MousePos.x, io.MousePos.y))
    {
        return;
    }
    bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Right) || ImGui::IsMouseClicked(ImGuiMouseButton_Middle);
    pointer->mouse_joined = pointer->mouse_joined || state->on || clicked;
    if (!pointer->mouse_joined)
    {
        return;
    }
    if (!state->on)
    {
        place(view, io.MousePos.x, io.MousePos.y, state);
    }
    if (io.MouseDown[ImGuiMouseButton_Right])
    {
        state->buttons = static_cast<uint16_t>(state->buttons | button_bit(NetPointerButton::right));
    }
    if (io.MouseDown[ImGuiMouseButton_Middle])
    {
        state->buttons = static_cast<uint16_t>(state->buttons | button_bit(NetPointerButton::middle));
    }
}

void game_pointer_update(GamePointer* pointer, const TouchUi* ui, const StreamView* view, NetPointerState* state)
{
    *state = NetPointerState{};
    if (!view->drawn || view->frame_width <= 0.0f || view->frame_height <= 0.0f || ui->fingers == nullptr)
    {
        return;
    }
    for (int32_t i = 0; i < ui->fingers->count && !state->on; i++)   // one pointer: the first finger's
    {
        const TouchFinger* finger = &ui->fingers->fingers[i];
        // One already up is only a touch when it went down in this same frame.
        if (finger->owner == OWNER && (finger->began || !finger->lifted))
        {
            place(view, finger->x, finger->y, state);
            state->buttons = button_bit(NetPointerButton::left);
        }
    }
    read_mouse(pointer, ui, view, state);
}
