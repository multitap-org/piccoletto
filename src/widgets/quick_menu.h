#pragma once

// The quick menu over GAMEPAD and REMOTE PLAY (Andrés, 2026-11-20; the
// mockup: https://claude.ai/artifact/53qEApFSH3rxkxRHUyHjJo): a sidebar that
// slides in from the right. It replaces the pads' title bar and the old ☰
// sheet: the host, switch to the other mode, REMOTE PLAY's SHADER, SCALING
// (MAX OFFSCREEN with INTEGER (AUTO)), FILTER, COLOR PROFILE and PACING,
// PAUSE / RESUME (the host's PAUSE, REMOTE PLAY granted), EDIT LAYOUT, DEVICES
// (SETTINGS granted), SHOW / HIDE TOUCH CONTROLS (a real gamepad in REMOTE PLAY),
// STATISTICS (REMOTE PLAY, stream_stats.h; checked while shown), ROTATE, LEAVE. It is retroui's touch_sidebar with piccolo's look (its ☰
// sidebar on the phone HOME): the header MENU and ›, then a list a finger
// drags to scroll (touch_list), the host with its online lamp first. The
// screen behind is dimmed and takes no taps; a tap outside, the › or B
// closes it.
//
// Opened by the see-through arrow at the top right (quick_menu_arrow, drawn
// by GAMEPAD instead of the title bar; REMOTE PLAY's ☰ square, retroui's stats_hud) or by holding START on a gamepad
// (app_input.cpp; START reaches the host meanwhile, so the game may pause, which
// fits a menu opening).

#include <cstdint>

#include "localization.h"
#include "piccoletto_settings.h"
#include "screens.h"
#include "touch_list.h"
#include "touch_sidebar.h"
#include "touch_ui.h"

struct QuickMenu
{
    // Its own widths (Andrés): half the screen in landscape, nearly all of it in portrait.
    TouchSidebar sidebar = {.share_portrait = 0.9f, .share_landscape = 0.5f};
    TouchDrag drag = {};
    float scroll = 0.0f;               // the list's, retro pixels
    bool  settings_changed = false;    // SHADER, the picture or PACING changed: save them when it closes
};

// HEADLESS MODE's item (REMOTE PLAY while streaming).
enum class HeadlessItem
{
    none,
    go,          // HEADLESS MODE
    give_back,   // PLAY ON <host>
};

struct QuickMenuState
{
    Screen      current = Screen::gamepad;   // the screen it's over (it offers the other one)
    const char* host = "";
    bool        online = false;
    bool        other_mode = true;           // the other screen may be opened on this host (it grants it; not a guest for GAMEPAD)
    bool        devices = false;             // SETTINGS granted: DEVICES
    bool        touch_toggle = false;        // REMOTE PLAY with a real gamepad: SHOW / HIDE TOUCH CONTROLS
    bool        touch_shown = false;
    HeadlessItem headless = HeadlessItem::none;   // `host` names the host for giving it back
    bool        pause = false;               // the host offers PAUSE (REMOTE PLAY granted, a game running)
    bool        paused = false;              // ... and a player paused it (it reads RESUME)
    const char* start_console = nullptr;     // REMOTE PLAY: the host offers our port's console ("GBA 2": ▶ GBA 2)
    bool        stats = false;               // REMOTE PLAY: STATISTICS
    bool        stats_shown = false;
};

// Starts it sliding in from the right, its list at the top.
void quick_menu_open(QuickMenu* menu);

// Draws it (it opens and ends its own overlay window). SHADER and PACING go in *change
// (the app sets them after the frame). Returns what was picked; NavRequest::menu = close it.
NavRequest quick_menu_draw(QuickMenu* menu, const TouchUi* ui, const Localization* strings, const QuickMenuState* input,
                           const PiccolettoSettings* settings, SettingsChange* change);

// The pads' see-through arrow at the top right: true when tapped.
bool quick_menu_arrow(const TouchUi* ui);
