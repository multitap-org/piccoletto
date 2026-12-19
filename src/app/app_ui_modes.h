#pragma once

// Which screen is up: going to one (and what leaving and entering each does:
// saving, connecting, the stream), what a tap asked for (NavRequest), back,
// the quick menu open and closed, links, turning the screen.
// (app_ui_modes.cpp; each function's comment is at its definition.)

#include "quick_menu.h"
#include "screens.h"

struct App;

struct AppOverlays
{
    bool           menu_open = false;   // the quick menu over GAMEPAD / REMOTE PLAY
    QuickMenu      quick_menu = {};
    bool           devices_open = false; // DEVICES over GAMEPAD / REMOTE PLAY (SETTINGS granted)
};

// The quick menu
void close_menu(App* app);
void open_menu(App* app);

// Going to a screen
void go_to(App* app, Screen screen);
// Out of GAMEPAD or REMOTE PLAY to HOME (the connection gone, HOME, BACK):
// the noise plays there first, then HOME (update_stream). Elsewhere: HOME now.
void leave_mode(App* app);

// What a tap asked for
void handle_action(App* app, NavRequest action);

// FIRST START
void first_start_finish(App* app);

// Back
void go_back(App* app);

// Links
void open_link(App* app, const char* link);
