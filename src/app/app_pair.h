#pragma once

// PAIR's glue: what its screen shows (from hosts.pair and hosts.code), what
// its taps do, the example steps for testing, SEND CODE.
// (app_pair.cpp; each function's comment is at its definition.)

#include "app_includes.h"

struct App;

// PAIR (Andrés, 2026-11-25; pair_screen.h): PAIR A DEVICE follows hosts.pair,
// GENERATE PAIRING CODE hosts.code. pair_view runs once a frame while PAIR is
// open (drawn here, or by the page in the browser: web_shell.h); pair_tap
// does what a tap (or the page) asked.
struct PairLists
{
    const char* names[HOSTS_MAX_FOUND] = {};
    const char* kinds[HOSTS_MAX_FOUND] = {};
    int32_t     count = 0;
};

struct AppPair
{
    PairScreen     screen       = {};
    PairStatus     last  = PairStatus::idle;   // hosts.pair last frame (a failure goes back to the list)
    PairStep       step  = PairStep::list;     // PAIR A DEVICE's step
    bool           internet = false;           // typing: ENTER A CODE (else a device on this network)
    bool           entered = false;            // typing: the code went out (checking it)
    std::string    name;                       // typing: the device picked ("" = THE OTHER DEVICE)
    int32_t        host  = -1;                 // done: the new host (index in hosts.known)
    std::string    beacon;                     // ENTER A CODE and GENERATE PAIRING CODE go through it
                                                    // ("" = the default; a link's)
    std::string    granted;                    // done: what it lets this phone use, as shown
    int32_t        example = 0;     // --screen pair-typing / pair-code / pair-paired: 1 / 2 / 3
};

// Words for a device
const char* kind_label(NetAppKind kind);

// PAIR's view
void pair_view(App* app, PairView* view, PairLists* lists);

// PAIR's taps
NavAction pair_tap(App* app, PairTap tap, int32_t found_count);

// Drawing
void pair_example(App* app, PairView* view);
NavAction draw_pair(App* app);
