#pragma once

// PAIR's glue: what its screen shows (from hosts.pair's try and hosts.code's offer), what
// its taps do, the example steps for testing, SEND CODE.
// (app_pair.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "hosts.h"
#include "pair_screen.h"
#include "pairing.h"
#include "screens.h"

struct App;

// PAIR (Andrés, 2026-11-25; pair_screen.h): PAIR A DEVICE follows hosts.pair's
// try (pair_update, once a frame while PAIR is open; Pairing holds the pick),
// GENERATE PAIRING CODE hosts.code's offer. pair_view is what is shown (drawn here,
// or by the page in the browser: web_shell.h); pair_tap does what a tap (or
// the page) asked.
struct PairLists
{
    const char* names[NET_DISCOVERY_LIST_MAX] = {};
    const char* kinds[NET_DISCOVERY_LIST_MAX] = {};
    bool        paired[NET_DISCOVERY_LIST_MAX] = {};
    int32_t     count = 0;
};

struct AppPair
{
    PairScreen  screen  = {};
    Pairing     pairing;        // PAIR A DEVICE's pick and the beacon (net/pairing.h; the steps are hosts.pair's)
    std::string granted;        // done: what it lets this phone use, as shown
    int32_t     example = 0;    // --screen pair-typing / pair-code / pair-paired: 1 / 2 / 3
    // A failed try's card (PAIRING FAILED / PAIRING TIMED OUT, and why), as
    // piccolo's: shown PAIR_NOTICE_MS from notice_ms while PAIR is back on its list.
    uint64_t    notice_ms = 0;  // 0 = none
    Str         notice_title = Str::net_pair_failed;
    Str         notice_reason = HOSTS_NO_TEXT;
};

constexpr uint64_t PAIR_NOTICE_MS = 2500;   // piccolo's NOTICE_CARD_MS

// What `caps` lets this phone use, in PAIR's translated words ("GAMEPAD,
// REMOTE PLAY"; "-" for nothing): PAIR and SETTINGS' PAIRED DEVICES.
constexpr size_t CAPS_TEXT_MAX = 160;
void pair_caps_text(const Localization* strings, NetCaps caps, char* out, size_t capacity);

// Following the pairing
void pair_update(App* app);

// PAIR's view
void pair_view(App* app, PairScreenState* view, PairLists* lists);

// PAIR's taps
NavRequest pair_tap(App* app, PairScreenPress tap, int32_t found_count);

// Drawing
void pair_example(App* app, PairScreenState* view);
NavRequest draw_pair(App* app, PairScreenPress* tap, int32_t* found_count);
