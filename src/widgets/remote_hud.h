#pragma once

// REMOTE PLAY's HUD (Andrés, 2026-12-18; the mockup: piccolo-agents
// docs/mockups/piccoletto-hud): retroui's stats_hud fed with this app's
// connection. Two see-through squares at the screen's top right: the HUD
// square (signal bars, also the basic indicator: white, then amber, then red
// with fewer bars) shows and hides the card, the ☰ square opens the quick
// menu. The card says who this phone is (its port's LED), the ping with its
// bars and loss, the frame rate and bitrate, and the losses while there are
// any. No host name: the quick menu's header has it.
//
// The card moves with a finger anywhere in the picture, snapping lightly
// near a corner; each orientation keeps its place (piccoletto.cfg). It lies
// between the picture and the pad: the pad's buttons stay on top and work.
// MENU > DEBUG > REMOTE PLAY: HUD ... shows it with example numbers.

#include <cstdint>

#include "localization.h"
#include "pad_layout.h"
#include "pad_link.h"
#include "screens.h"
#include "stats_hud.h"
#include "touch_ui.h"

struct RemoteHud
{
    bool         shown = false;    // the card (the HUD square's tap); hidden at every start
    StatsHudCard card;             // what it says this frame (remote_hud_fill)
    StatsHudSpot spot;             // its place in this orientation (the app gives it from the settings)
    StatsHudDrag drag;
    bool         dropped = false;  // out: let go somewhere new this frame (the app saves `spot`)
};

// Who this phone is on the host, for the card's first line.
enum class HudRole
{
    player,     // a paired phone with GAMEPAD
    guest,      // a guest link's player
    watching,   // a spectator: no port
};

// The card's lines from the connection. `port`: 1..4, 0 none yet.
// `console`: the link cable's console streamed ("GBA 2"), after who this
// phone is; nullptr or "": none.
void remote_hud_fill(StatsHudCard* card, const Localization* strings, const PadLink* link, int32_t port, HudRole role,
                     const char* console);

// The card over the picture (x, y, width, height, retro pixels), moved by a
// finger that isn't on the pad's parts (`frame` and `layout`; nullptr: no pad
// over the picture). Call before the pad plays. Nothing while hidden.
void remote_hud_draw_card(RemoteHud* hud, const TouchUi* ui, float x, float y, float width, float height, const PadFrame* frame,
                          const PadLayout* layout);

// The two squares: NavRequest::hud (show / hide the card), NavRequest::menu (the quick menu) or none.
NavRequest remote_hud_draw_squares(const RemoteHud* hud, const TouchUi* ui);
