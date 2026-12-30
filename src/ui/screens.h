#pragma once

// What the screens share: which screen is up (Screen) and what a tap asks the
// app to do (NavRequest).

#include <cstdint>

// What a screen asks the app to do when something on it is tapped.

enum class NavRequest
{
    none,
    home,          // back to HOME
    menu,          // the ☰: HOME's MENU sidebar, the quick menu open / closed on the pads
    settings,      // HOME's MENU: SETTINGS
    rotate,        // turn the screen (portrait <-> landscape)
    pair,
    gamepad,
    remote_play,
    devices,       // open / close DEVICES over GAMEPAD or REMOTE PLAY
    edit_layout,   // EDIT LAYOUT on the current pad
    edit_done,     // EDIT LAYOUT's DONE: save the layouts
    touch_controls,   // REMOTE PLAY: show / hide the touch controls
    stats,            // REMOTE PLAY: show / hide STATISTICS (both sides' numbers)
    hud,              // REMOTE PLAY: the HUD square, show / hide the HUD card
    fold_squares,     // REMOTE PLAY: the squares' arrow, fold them or open them
    measure,          // HOME: speed-test the selected host now
    go_headless,      // REMOTE PLAY: take the game (the host's window hides)
    play_on_host,     // REMOTE PLAY: give it back (the host shows its window again)
    pause,            // GAMEPAD / REMOTE PLAY: the host's PAUSE (REMOTE PLAY granted): pause or resume its game
    start_console,    // REMOTE PLAY: ▶ GBA N, the link cable console of our port starts on the host
    rooms,            // HOME's MENU: PUBLIC GAME ROOMS
    debug,            // SETTINGS' DEBUG: the previews (from DEBUG: back to SETTINGS)
};

enum class Screen
{
    home,
    pair,
    gamepad,
    remote_play,
    settings,
    debug,      // the previews (app_debug.h); not one the page goes to
    first_start,   // FIRST START, once before HOME (first_start_screen.h); the page has its own card
    rooms,         // PUBLIC GAME ROOMS (app_rooms.h); the page has none: the beacon's own page lists them there
};

// "GAMEPAD" etc., for logs (English on purpose).
const char* nav_request_name(NavRequest action);
