#pragma once

// piccoletto in the browser with its controls in the page (Andrés,
// 2026-11-22: "the app remains the same, the controls are outside"). The
// app runs as everywhere else; only its ImGui screens aren't drawn (the
// canvas shows REMOTE PLAY's picture). The page drives it through this
// bridge:
//
//   page -> app   piccoletto_web_command(command, a, b, text): queued here,
//                 run by app_web.cpp at the start of the next frame through its
//                 own go_to / handle_action (one path for both UIs);
//                 piccoletto_web_pad(bits): the HTML touch pad, as RetroPad
//                 bits (merged with the real gamepads like the touch pad);
//                 piccoletto_web_pad_show(on): that pad is shown or hidden.
//   app -> page   piccoletto_web_state(): the app's state as JSON, written
//                 by app_web.cpp into a fixed buffer every frame.
//
// The queue and the JSON are frontends-common's (web_commands.h,
// web_document.h). Natively the bridge is compiled but never active.

#include <cstddef>
#include <cstdint>

#include "web_commands.h"
#include "web_document.h"

// What the page can ask for (the numbers are the page's too: PICCOLETTO_CMD in piccoletto-shell.js).
enum class WebCommand : int32_t
{
    go = 0,               // a: the screen (Screen: 0 home, 1 pair, 2 gamepad, 3 remote_play, 4 settings; not 6 first_start: a card)
    // select, forget, measure and move_device act on an index into a list the
    // page read from its last poll, which may have changed: their `text` is the
    // name the page saw at that index and the app refuses when it differs.
    select = 1,           // a: HOME's selected host (index in hosts.known.list), text: its name
    menu = 2,             // a: 1 opens the quick menu, 0 closes it
    pair_enter = 3,       // text: the code typed (PAIR A DEVICE; in a browser ENTER A CODE at once)
    pair_cancel = 4,      // PAIR's CANCEL
    pair_done = 5,        // PAIRED's DONE: HOME with the new host
    forget = 6,           // a: the known host to forget, text: its name
    measure = 7,          // a: the known host to speed-test, text: its name
    set_name = 8,         // text: this device's name (cut to NET_DEVICE_NAME_TYPED_MAX characters)
    set_shader = 9,       // a: the preset index (the GPU path's list)
    set_pacing = 10,      // a: 0 latency, 1 balanced, 2 smooth
    set_vibrate = 11,     // a: 1 on
    headless = 12,        // a: 1 HEADLESS MODE, 0 PLAY ON the host
    pause = 13,           // the host's PAUSE (toggles)
    devices = 14,         // a: 1 asks for the host's ports (DEVICES shown), 0 not
    move_device = 15,     // a: index in the host's device list, text: its name, b: the port (0-based; -1 = none)
    shader_answer = 16,   // a: 1 KEEP, 0 REVERT (the slow preset check)
    open_link = 17,       // text: a link (a guest link: straight into REMOTE PLAY)
    pair_lan = 18,        // a: PAIR with the found device `a` on the LAN, or ENTER A CODE (a = their count)
    pair_mode = 19,       // a: 0 PAIR A DEVICE, 1 GENERATE PAIRING CODE (shows a code)
    set_theme = 20,       // a: the theme (RetroUiTheme's order, the state's settings.themes)
    first_start_done = 21,   // the page's first start card's START (the name and theme were sent before it)
    set_stats = 22,       // a: STATISTICS' level, the HUD card's (piccoletto_settings.h: STATISTICS_*)
    bad_link_ok = 23,     // the card of a guest link that doesn't check out: OK
    // REMOTE PLAY's picture (frontends-common's picture_settings.h lists):
    set_scaling = 24,         // a: SCALING's index
    set_max_offscreen = 25,   // a: MAX OFFSCREEN in half percents (0..100: 0% to 50%)
    set_filter = 26,          // a: FILTER's index
    set_color_profile = 27,   // a: COLOR PROFILE's index
    set_user_name = 28,       // text: NICKNAME (cut as set_name's; empty: none), a: 1 for this visit only (a guest's card)
};

// The page pad's own button past the RetroPad's 16 (frontends-common's web/multitap-pad.js: QUICK;
// its MENU, bit 17, is piccolo's and the page never asks for it): the quick menu.
constexpr uint32_t WEB_PAD_QUICK_BIT = 1u << 16;

constexpr size_t WEB_SHELL_STATE_SIZE = 32 * 1024;

struct WebShell
{
    bool            active = false;     // the page has the controls
    WebCommandQueue commands;           // WebCommand's numbers; each with its a, b and text
    uint32_t        pad_bits = 0;       // the HTML touch pad (RetroPad bits; 16 = the quick menu)
    bool            pad_shown = false;  // the HTML touch pad is on the page (the room around the picture follows it)
    WebDocument     state;              // over the two buffers below (web_shell_attach)
    char            state_writing[WEB_SHELL_STATE_SIZE] = {};
    char            state_published[WEB_SHELL_STATE_SIZE] = {};
};

// The bridge's exported functions talk to this one (the one in App, app.h),
// whose state starts empty. nullptr: to none.
void web_shell_attach(WebShell* shell);

// The one attached (nullptr before main attaches it): what the page's exported
// functions (platform/web_shell_web.cpp) talk to.
WebShell* web_shell_attached();
