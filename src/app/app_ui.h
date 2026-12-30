#pragma once

// One frame of piccoletto's own screens: the screen that is up and what is
// drawn over it (the pause strip, the guest's and watcher's cards, DEVICES,
// the quick menu, KEEP / REVERT).
// (app_ui.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <vector>

#include "debug_screen.h"
#include "first_start_screen.h"
#include "home_screen.h"
#include "net_noise.h"   // NET_KEY_SIZE
#include "net_settings.h"
#include "ports_widget.h"
#include "remote_hud.h"
#include "screens.h"
#include "settings_screen.h"
#include "touch_pad.h"

struct App;

struct AppScreens
{
    HomeScreen     home       = {};
    uint8_t        home_key[NET_KEY_SIZE] = {};   // HOME's host by its key: its place moves when another leaves the list
    uint32_t       home_generation = 0;           // the list's (hosts.known.generation) `home.selected` is a place in
    SettingsScreen settings = {};
    DebugScreen    debug      = {};
    PortsWidget   ports      = {};   // the ports' tabs over the pads, and DEVICES
    std::vector<NetDevice> example_devices;   // --screen devices without a host
    TouchPad       touch_pad;         // the pad's layouts, EDIT LAYOUT and touch_layouts.cfg (touch_pad.h)
    RemoteHud      hud;               // REMOTE PLAY's squares and HUD card (remote_hud.h)
    uint64_t       guest_ready_at = 0;   // a guest's REMOTE PLAY: when what it may do was last shown
    bool           bad_link = false;     // a guest link that doesn't check out: its card until OK (open_link)
    uint32_t       guest_shown_what = 0xffffffffu;
    // HEADLESS MODE's card (Andrés, 2026-12-16, Q9): once a stream, to the
    // owner (a paired host), a few seconds; HOLD START takes the game.
    uint64_t       headless_card_since = 0;   // shown since (0: not now)
    bool           headless_card_done = false;   // already shown in this stream

    Screen         debug_back = Screen::settings;   // where DEBUG's back goes: the screen it was opened from

    // FIRST START (first_start_screen.h): the screen, and whether this start
    // shows it (a plain start while not done: piccoletto_settings_first_start_shown;
    // the page's card follows it too). DEBUG's preview works on the real
    // settings and gives them back when it is left.
    FirstStartScreen   first_start;
    bool               first_start_pending = false;
    bool               first_start_preview = false;
    PiccolettoSettings first_start_saved;   // (the preview: the settings before it)
    bool               guide_gamepad = false;    // the button guide shows the gamepad's keys (it was used last)
    bool               keyboard_there = false;   // a real keyboard (platform_has_keyboard, asked now and then)
    uint64_t           keyboard_asked_ms = 0;
};

// The frame
void draw_screen(App* app);

// HEADLESS MODE's card shows now (it starts with the owner's stream, and
// goes after a few seconds or once headless). While it shows, HOLD START
// takes the game instead of opening the quick menu.
bool headless_card_shown(App* app, uint64_t now_ms);
