#pragma once

// CONNECTING and RECONNECTING over GAMEPAD and REMOTE PLAY, with the VHS look
// of frontends-common's vhs_effect.h (Andrés, 2026-12-18; piccolo-agents
// docs/mockups/vhs-tracking).
//
//   CONNECTING    on entering REMOTE PLAY, and when the host moves us to
//                 another console: 5 s of a tape looking for its signal. Not
//                 in GAMEPAD, which has no picture (Andrés, 2026-12-25).
//   RECONNECTING  nothing has come from the host for NET_SESSION_SILENT_MS:
//                 the session isn't dropped, it holds up to
//                 NET_SESSION_HOLD_MS (multitap-net's net_timing.h) and keeps
//                 trying (Andrés, 2026-12-17). It says the real time since the
//                 host's last word as its PING, and the seconds left. When the
//                 host answers it shows the new ping and goes, and the mode
//                 simply goes on; at the end of the hold the connection closes
//                 as any other does.
//
// Leaving REMOTE PLAY, the picture is lost in the same noise, without words.
//
// REMOTE PLAY: the effect plays on the picture (its VideoOutput's VHS pass,
// under the shader preset); GAMEPAD has no picture, so RECONNECTING's noise is
// drawn over the pad with plain rectangles. The words (retroui's vhs_osd.h) are drawn here.

#include <cstdint>

#include "stats_hud.h"
#include "vhs_effect.h"
#include "vhs_osd.h"

struct Localization;
struct StreamView;
struct TouchUi;

constexpr uint64_t HELD_LEAVING_MS = 1000;

struct HeldConnecting
{
    bool        connected = false;   // in a mode with the connection ready, last frame
    bool        leaving = false;     // the mode is being left: no words
    VhsEffect   vhs = {};
    VhsParams   params = {};         // this frame's knobs
    VhsOsdFacts facts = {};
};

// Each frame, from how long the session has been silent (PadLink's
// silent_ms; 0 = it's heard), its `ping_ms` and whether it's still there
// (`connected`: in a mode, the connection ready). A hold that ends without it
// (closed at NET_SESSION_HOLD_MS, or the mode left) just stops. `picture`: the
// mode is REMOTE PLAY, entered with CONNECTING.
void held_connecting_update(HeldConnecting* held, uint32_t silent_ms, uint32_t ping_ms, bool connected, bool picture,
                            uint64_t now_ms);

// CONNECTING again: the host moved us to another console. Nothing while RECONNECTING shows.
void held_connecting_again(HeldConnecting* held, uint64_t now_ms);

// The mode is left: the noise alone, for HELD_LEAVING_MS.
void held_connecting_leave(HeldConnecting* held, uint64_t now_ms);

// Whether anything shows this frame.
bool held_connecting_shown(const HeldConnecting* held);

// After the mode's screen was drawn. `picture`: the effect already plays on
// it, only the words are drawn, over it; nullptr (GAMEPAD): the noise too,
// over the whole screen. `squares`: where REMOTE PLAY's are, the words go
// under them (nullptr: none).
void held_connecting_draw(const HeldConnecting* held, const TouchUi* ui, const Localization* strings, const StreamView* picture,
                          const StatsHudRect* squares);
