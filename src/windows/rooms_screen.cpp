// PUBLIC GAME ROOMS: the beacon's list, a card for each room (rooms_screen.h).

#include "rooms_screen.h"

#include <cmath>
#include <cstdio>

#include "imgui.h"
#include "piccoletto_text.h"
#include "touch_header.h"

constexpr float CARD_PADDING = 10.0f;
constexpr float GAP          = 6.0f;
constexpr float LINE_GAP     = 5.0f;
constexpr float JOIN_HEIGHT  = 28.0f;
constexpr float JOIN_WIDTH   = 104.0f;   // sideways: at the card's right

static float card_height(const TouchUi* ui, bool landscape)
{
    float text = 3.0f * touch_ui_text_height(ui, TouchText::normal) + 2.0f * LINE_GAP;
    return 2.0f * CARD_PADDING + text + (landscape ? 0.0f : 8.0f + JOIN_HEIGHT);
}

// True when JOIN ROOM was tapped.
static bool draw_room(const TouchUi* ui, const Localization* strings, const RoomRow* row, int32_t index, bool landscape, float x,
                      float y, float width)
{
    const RetroUiPalette* palette = &ui->palette;
    float height = card_height(ui, landscape);
    touch_ui_face(ui, x, y, width, height, palette->panel_face);
    float inner_x = x + CARD_PADDING;
    float inner_width = width - 2.0f * CARD_PADDING;
    float text_width = landscape ? inner_width - JOIN_WIDTH - CARD_PADDING : inner_width;
    float line_height = touch_ui_text_height(ui, TouchText::normal) + LINE_GAP;
    float line = y + CARD_PADDING;

    float name_width = text_width;
    if (row->has_ping)
    {
        char ping[24];
        std::snprintf(ping, sizeof(ping), piccoletto_text(strings, Str::rooms_ms), static_cast<unsigned>(row->ping_ms));
        float ping_width = touch_ui_text_width(ui, ping, TouchText::normal);
        touch_ui_text(ui, inner_x + text_width - ping_width, line, ping, palette->text_disabled, TouchText::normal);
        name_width -= ping_width + 6.0f;
    }
    touch_ui_text_fit(ui, inner_x, line, name_width, row->name, palette->text_highlight, TouchText::normal);
    line += line_height;
    touch_ui_text_fit(ui, inner_x, line, text_width, row->game, palette->text, TouchText::normal);
    line += line_height;
    char seats[96];
    std::snprintf(seats, sizeof(seats), piccoletto_text(strings, Str::rooms_seats_taken), static_cast<unsigned>(row->players_in),
                  static_cast<unsigned>(row->player_seats), static_cast<unsigned>(row->spectators_in),
                  static_cast<unsigned>(row->spectator_seats));
    touch_ui_text_fit(ui, inner_x, line, text_width, seats, palette->text_disabled, TouchText::normal);

    float join_width = landscape ? JOIN_WIDTH : inner_width;
    float join_x = landscape ? x + width - CARD_PADDING - JOIN_WIDTH : inner_x;
    float join_y = landscape ? std::floor(y + (height - JOIN_HEIGHT) * 0.5f) : y + height - CARD_PADDING - JOIN_HEIGHT;
    if (row->full)
    {
        const char* full = piccoletto_text(strings, Str::rooms_full);
        float full_width = touch_ui_text_width(ui, full, TouchText::normal);
        touch_ui_outline(ui, join_x, join_y, join_width, JOIN_HEIGHT, 1.0f, palette->text_disabled);
        touch_ui_text(ui, std::floor(join_x + (join_width - full_width) * 0.5f),
                      touch_ui_centered_text_y(ui, join_y, JOIN_HEIGHT, TouchText::normal), full, palette->text_disabled,
                      TouchText::normal);
        return false;
    }
    char id[24];
    std::snprintf(id, sizeof(id), "##join%d", static_cast<int>(index));
    return touch_ui_button(ui, id, join_x, join_y, join_width, JOIN_HEIGHT, piccoletto_text(strings, Str::rooms_join),
                           TouchButton::primary, TouchText::normal);
}

// Keeps the list in its bounds after a drag, the wheel or the gamepad's focus.
static void scroll_list(RoomsScreen* screen, const TouchUi* ui, float list_top, float list_height, float content)
{
    bool held = false;
    touch_ui_area(ui, "##rooms_scroll", 0.0f, list_top, touch_ui_width(ui), list_height, &held, TouchNav::taps_only);
    if (held)
    {
        screen->scroll -= ImGui::GetIO().MouseDelta.y / static_cast<float>(ui->scale);
    }
    screen->scroll -= ImGui::GetIO().MouseWheel * 16.0f;
    if (ui->focus != nullptr && ui->focus->has && ui->focus->y + ui->focus->height > list_top)   // (not the header's arrow)
    {
        float bottom = ui->focus->y + ui->focus->height + CARD_PADDING;
        if (ui->focus->y < list_top)
        {
            screen->scroll -= list_top - ui->focus->y;
        }
        else if (bottom > list_top + list_height)
        {
            screen->scroll += bottom - (list_top + list_height);
        }
    }
    float most = content > list_height ? content - list_height : 0.0f;
    screen->scroll = screen->scroll < 0.0f ? 0.0f : (screen->scroll > most ? most : screen->scroll);
}

RoomsScreenPress rooms_screen_draw(RoomsScreen* screen, const TouchUi* ui, const Localization* strings, const RoomRow* rows,
                                   int32_t count, bool loaded, bool failed)
{
    const RetroUiPalette* palette = &ui->palette;
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    bool landscape = width > height;
    RoomsScreenPress press;
    if (touch_header_back(ui))
    {
        press.action = NavRequest::home;
    }
    touch_header_page_title(ui, piccoletto_text(strings, Str::rooms_public), true, 0, palette->text_highlight);

    float list_top = touch_header_bottom(ui) + 6.0f;
    float list_height = height - list_top;
    touch_ui_push_clip(ui, 0.0f, list_top, width, list_height);
    float x = TOUCH_HEADER_MARGIN;
    float column = width - 2.0f * TOUCH_HEADER_MARGIN;
    float y = list_top + 2.0f - screen->scroll;

    // What there is to say first: how joining works, or why there are no rooms.
    Str text = Str::rooms_public_looking;
    if (failed)
    {
        text = Str::rooms_public_failed;
    }
    else if (loaded)
    {
        text = count > 0 ? Str::rooms_asks_help : Str::rooms_public_none;
    }
    y += touch_ui_text_wrapped(ui, x + 2.0f, y, column - 4.0f, piccoletto_text(strings, text), palette->text_disabled,
                               TouchText::normal) + 8.0f;
    for (int32_t i = 0; i < count; i++)
    {
        if (draw_room(ui, strings, &rows[i], i, landscape, x, y, column))
        {
            press.join = i;
        }
        y += card_height(ui, landscape) + GAP;
    }
    if (loaded || failed)
    {
        press.refresh = touch_ui_button(ui, "##rooms_refresh", x, y + 2.0f, column, JOIN_HEIGHT,
                                        piccoletto_text(strings, Str::rooms_refresh), TouchButton::normal, TouchText::normal);
        y += 2.0f + JOIN_HEIGHT + TOUCH_HEADER_MARGIN;
    }
    // (Last: the buttons get their taps first.)
    scroll_list(screen, ui, list_top, list_height, y + screen->scroll - list_top);
    touch_ui_pop_clip();
    return press;
}
