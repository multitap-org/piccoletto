#pragma once

// PUBLIC GAME ROOMS: the rooms anyone may ask to join, from the beacon's list,
// a card each: the name the beacon gave its host, the game, the seats, the ping and
// JOIN ROOM. The words are piccolo's (its NETPLAY window). Drawing only.

#include <cstdint>

#include "localization.h"
#include "screens.h"
#include "touch_ui.h"

struct RoomRow
{
    const char* name = "";
    const char* game = "";
    uint32_t    players_in = 0;        // guests only
    uint32_t    player_seats = 0;
    uint32_t    spectators_in = 0;
    uint32_t    spectator_seats = 0;
    bool        has_ping = false;
    uint32_t    ping_ms = 0;
    bool        full = false;          // no JOIN ROOM
};

struct RoomsScreen
{
    float scroll = 0.0f;   // retro pixels
};

struct RoomsScreenPress
{
    NavRequest action = NavRequest::none;   // back
    int32_t    join = -1;                   // the row
    bool       refresh = false;
};

// `loaded`: a list came (with no rows, there are no rooms); `failed`: the last
// request didn't get one.
RoomsScreenPress rooms_screen_draw(RoomsScreen* screen, const TouchUi* ui, const Localization* strings, const RoomRow* rows,
                                   int32_t count, bool loaded, bool failed);
