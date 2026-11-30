#pragma once

// piccoletto's state: one App, owned by main and handed to every app_*.cpp.
// Its members are grouped by the file that works on them: one struct per
// app_*.cpp, defined in that file's header.

#include "app_includes.h"

#include "app_files.h"
#include "app_ui_modes.h"
#include "app_input.h"
#include "app_pair.h"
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
    bool           shell_started = false;   // app_shell_create was called (app_shutdown destroys the shell)
    bool           started    = false;   // app_startup finished (app_shutdown closes the rest)
    bool           testing    = false;   // opened with --screen: the modes stay without a host
    bool           testing_watch = false;   // --screen remote_play-watching: REMOTE PLAY as a host without GAMEPAD gives it
    WebShell       web;               // the browser: the page has the controls (web_shell.h)

    AppFiles   files;   // settings/ and the files in it (app_files.h)
    AppModes   modes;   // what is open over the pads (app_ui_modes.h)
    AppInput   input;   // fingers, the real gamepads, the pad sent (app_input.h)
    AppPair    pair;    // PAIR: its screen, the pairing it shows (app_pair.h)
    AppShaders shaders; // REMOTE PLAY SHADER: the library, the preset, KEEP / REVERT (app_shaders.h)
    AppStream  stream;  // REMOTE PLAY's picture and its last second (app_stream.h)
    AppScreens screens; // the screens' own state (app_ui.h)
};

constexpr int32_t MAX_SHOWN_HOSTS = 32;   // HOME and SETTINGS list at most this many
