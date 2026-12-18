#pragma once

// CONNECTING held over GAMEPAD and REMOTE PLAY (Andrés, 2026-12-17): when
// nothing has come from the host for NET_SESSION_SILENT_MS the session isn't
// dropped; it holds up to NET_SESSION_HOLD_MS (multitap-net's net_timing.h)
// and keeps trying. Meanwhile the screen shows CONNECTING (frontends-common's
// screen_effect_signal.h: the noise and the VHS tracking bar, held, its fill
// running down) with the seconds left on its caption ("CONNECTING… 54").
// When the host answers again the bar goes down and off and the mode simply
// goes on; at the end of the hold the connection closes as any other does.
//
// REMOTE PLAY: the effect plays on the picture (the screen effect pass of its
// VideoOutput); GAMEPAD has no picture, so the same knobs are drawn over the
// pad with plain rectangles (noise as scattered dots, the bar, its fill).
// Either way the caption is drawn here.
//
// Also on entering a mode (Andrés, 2026-12-18: "cuando recien te conectas
// tambien sale el connecting por unos segundos, puro eye candy"): piccolo's
// CONNECTING (screen_effect_connecting_at, SCREEN_EFFECT_CONNECTING_MS) plays
// once over the first picture or the pad.

#include <cstdint>

#include "screen_effect_signal.h"

struct Localization;
struct TouchUi;

struct HeldConnecting
{
    bool     held = false;         // shown now (the session is silent)
    bool     connected = false;    // in a mode with the connection ready, last frame
    bool     intro = false;        // the entrance's CONNECTING playing
    bool     tuning = false;       // TUNING out of the mode (app_stream.cpp sets it after the update)
    uint64_t intro_start_ms = 0;
    bool     releasing = false;    // the host answered: the bar goes
    uint64_t release_start_ms = 0;
    float    release_fill = 0.0f;  // the bar's fill when it was let go (its last held frame's)
    uint32_t seconds_left = 0;     // the caption's countdown
    ScreenEffectParams  params = {};    // this frame's knobs
    ScreenEffectCaption caption = {};
};

// Each frame, from how long the session has been silent (PadLink's
// silent_ms; 0 = it's heard) and whether it's still there (`connected`: in
// a mode, the connection ready). A hold that ends without it (closed at
// NET_SESSION_HOLD_MS, or the mode left) just stops: CONNECTING's release
// is only for a session heard again.
void held_connecting_update(HeldConnecting* held, uint32_t silent_ms, bool connected, uint64_t now_ms);

// Whether anything shows this frame (held, or its end playing).
bool held_connecting_shown(const HeldConnecting* held);

// Over the whole screen, after the mode's screen was drawn. `picture`: the
// knobs already play on a picture (REMOTE PLAY's), only the caption is drawn;
// else (GAMEPAD) the noise and the bar are drawn too.
void held_connecting_draw(const HeldConnecting* held, const TouchUi* ui, const Localization* strings, bool picture);
