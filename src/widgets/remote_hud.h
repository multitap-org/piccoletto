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
// How much it says is SETTINGS' STATISTICS: FPS alone, DETAILED all of that,
// and what draws, TIMING the whole latency with its graph, both sides' last
// second too and which one is slow (stream_latency.h, stream_stats.h).
// The HUD square turns it off and back to its last level. It stays in the
// corner POSITION says, between the picture and the pad: the pad's buttons
// stay on top and work.
// MENU > DEBUG > REMOTE PLAY: HUD ... shows it with example numbers.

#include <cstdint>

#include "localization.h"
#include "pad_link.h"
#include "screens.h"
#include "stats_hud.h"
#include "touch_ui.h"

struct RemoteHud
{
    uint32_t       statistics = 0;   // this frame's level (STATISTICS_*; OFF: no card)
    StatsHudCorner corner = StatsHudCorner::top_left;
    StatsHudCard   card;             // what it says this frame (remote_hud_fill)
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
// phone is; nullptr or "": none. `game_fps`: the game's own rate (0: unknown).
// `renderer`: what draws here ("VULKAN").
void remote_hud_fill(StatsHudCard* card, uint32_t statistics, const Localization* strings, const PadLink* link, int32_t port,
                     HudRole role, const char* console, double game_fps, const char* renderer);

// The card over the picture (x, y, width, height, retro pixels). Nothing at OFF.
void remote_hud_draw_card(const RemoteHud* hud, const TouchUi* ui, float x, float y, float width, float height);

// The two squares: NavRequest::hud (show / hide the card), NavRequest::menu (the quick menu) or none.
NavRequest remote_hud_draw_squares(const RemoteHud* hud, const TouchUi* ui);
