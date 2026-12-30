#pragma once

// PUBLIC GAME ROOMS: the beacon's list while its screen is up, and joining one
// of them: REMOTE PLAY as a guest, once its host accepts.
// (app_rooms.cpp; each function's comment is at its definition.)

#include "public_rooms.h"
#include "rooms_screen.h"

struct App;

struct AppRooms
{
    PublicRooms list;
    RoomsScreen screen;
    bool        joined_here = false;   // REMOTE PLAY's guest came from the list: its card goes back there
};

void rooms_enter(App* app);
void rooms_leave(App* app);
void rooms_update(App* app);
NavRequest draw_rooms(App* app, int32_t* join);
void rooms_join(App* app, int32_t place);
