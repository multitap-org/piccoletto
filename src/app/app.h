#pragma once

// piccoletto's state: one App, owned by main and handed to every app_*.cpp.
// Its members are grouped by the file that works on them: one struct per
// app_*.cpp, defined in that file's header.
//
// The same words as piccolo's App mean other things here, on purpose: `ui` is
// retroui's TouchUi (piccolo's is its UiState), `input` is AppInput (piccolo's
// is the library's InputSystem), and the folders are files.settings_folder,
// not piccolo's AppPaths (piccoletto keeps only settings/: no cores, saves or
// states). See the coherence notes, l4 and l6.

#include "app_debug.h"
#include "app_links.h"
#include "app_shell.h"
#include "hosts.h"
#include "localization.h"
#include "piccoletto_settings.h"
#include "screens.h"
#include "touch_ui.h"
#include "web_shell.h"

#include "app_files.h"
#include "app_ui_modes.h"
#include "app_input.h"
#include "app_pair.h"
#include "app_rooms.h"
#include "app_shaders.h"
#include "app_stream.h"
#include "app_ui.h"

struct App
{
    AppShell       shell      = {};
    TouchUi        ui         = {};
    Screen         screen     = Screen::home;
    PiccolettoSettings    settings   = {};
    Hosts          hosts;             // the paired hosts, discovery, pairing, the connection
    bool           running    = false;
    bool           shell_tried = false;   // app_shell_create was called (app_shutdown destroys the shell)
    bool           started    = false;   // app_startup finished (app_shutdown closes the rest)
    bool           testing    = false;   // opened with --screen: the modes stay without a host
    bool           testing_reconnecting = false;   // DEBUG's HOME: RECONNECTING (every host that isn't ONLINE)
    uint64_t       testing_silent_since = 0;   // DEBUG's CONNECTING held: the fake silence started then (0 = none)
    bool           testing_headless_card = false;   // --screen remote_play-headless: HEADLESS MODE's card, no host
    bool           testing_watch = false;   // --screen remote_play-watching: REMOTE PLAY as a host without GAMEPAD gives it
    bool           testing_removed = false; // --screen remote_play-removed: a guest's card when the host KICKs it
    bool           testing_stats = false;   // --screen remote_play-stats: STATISTICS with example numbers
    HudPreview     testing_hud = HudPreview::none;   // --screen remote_play-hud-good / -worse / -bad: the HUD card's examples
    bool           testing_intro = false;   // --screen gamepad-intro / remote_play-intro: CONNECTING, again and again
    WebShell       web;               // the browser: the page has the controls (web_shell.h)
    AppLinks       links;             // piccoletto:// links: one copy takes them (app_links.h, as piccolo's)
    // The screens' words in LANGUAGE (piccoletto_text.h, as piccolo's App's
    // `strings`): started in app_startup, loaded again by apply_settings
    // when the setting changes.
    Localization   strings;
    AppLanguage    strings_setting = AppLanguage::count;   // the LANGUAGE `strings` was loaded for (count: not yet)

    AppFiles      files;      // settings/ and the files in it (app_files.h)
    AppOverlays   overlays;   // what is open over the pads: the quick menu, DEVICES (app_ui_modes.h)
    AppInput      input;      // fingers, the real gamepads, the pad sent (app_input.h)
    AppPair       pair;       // PAIR: its screen, the pairing it shows (app_pair.h)
    AppRooms      rooms;      // PUBLIC GAME ROOMS: the beacon's list (app_rooms.h)
    AppShaders    shaders;    // REMOTE PLAY SHADER: the library, the preset, KEEP / REVERT (app_shaders.h)
    AppStream     stream;     // REMOTE PLAY's picture and its last second (app_stream.h)
    AppScreens    screens;    // the screens' own state (app_ui.h)
};

constexpr int32_t MAX_SHOWN_HOSTS = 32;   // HOME and SETTINGS list at most this many
