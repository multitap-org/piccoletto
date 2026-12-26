#pragma once

// REMOTE PLAY's HUD (Andrés, 2026-12-18; the mockup: piccolo-agents
// docs/mockups/piccoletto-hud): retroui's stats_hud fed with this app's
// connection. See-through squares in a row under the picture on a screen held
// upright (Andrés, 2026-12-25), at the bottom right on one held sideways, where
// the pads have no buttons (Andrés, 2026-12-26), or where EDIT LAYOUT left them
// (retroui's hud_squares, as piccolo's): the gamepad shows
// and hides the touch controls; ↻ turns the screen, as the quick menu's ROTATE
// (Andrés, 2026-12-26); an arrow at the row's end folds them; the HUD square (signal bars, also the basic
// indicator: white, then amber, then red with fewer bars) shows and hides the
// card; the ☰ square opens the quick menu. The card says who this phone is (its port's LED), the ping with its
// bars and loss, the frame rate and bitrate, and the losses while there are
// any. No host name: the quick menu's header has it.
//
// How much it says is SETTINGS' STATISTICS: FPS alone, DETAILED all of that,
// and what draws, TIMING the whole latency with its graph, both sides' last
// second too and which one is slow (stream_latency.h, stream_stats.h).
// The card's small button goes to the next level, as piccolo's (Andrés,
// 2026-12-25); the HUD square only turns it off and back to its last one. It stays in the
// corner of the picture POSITION says, or where a finger (the mouse) dragged it
// on the screen: CUSTOM, as piccolo's STATISTICS (Andrés, 2026-12-25). Between
// the picture and the pad: the pad's buttons stay on top and work.
// MENU > DEBUG > REMOTE PLAY: HUD ... shows it with example numbers.

#include <cstdint>

#include "localization.h"
#include "pad_layout.h"
#include "pad_link.h"
#include "screens.h"
#include "stats_hud.h"
#include "touch_ui.h"

// The card's place on the screen: shares (0..1) of the room its top left can
// move in, so it stays put when the card or the window changes size.
struct HudSpot
{
    float x = 0.0f;
    float y = 0.0f;
};

// The finger that moves the card.
struct HudDrag
{
    bool    moving = false;   // past a tap: the card follows
    float   grab_x = 0.0f;    // where on the card it took it (retro pixels)
    float   grab_y = 0.0f;
    float   start_x = 0.0f;   // where it went down
    float   start_y = 0.0f;
    HudSpot spot;             // the card's place meanwhile
};

struct RemoteHud
{
    uint32_t       statistics = 0;   // this frame's level (STATISTICS_*; OFF: no card)
    StatsHudCorner corner = StatsHudCorner::top_left;
    bool           custom = false;   // at `spot` instead of `corner`
    HudSpot        spot;
    StatsHudCard   card;             // what it says this frame (remote_hud_fill)
    StatsHudRect   place;            // where the card was drawn last (retro pixels; empty: it wasn't)
    HudDrag        drag;
    bool           dropped = false;  // let go this frame at drag.spot: the app keeps it (CUSTOM)
    StatsHudRect   button;           // where the level's button was drawn last
    bool           button_held = false;
    bool           next_level = false;   // it was pressed this frame: the app changes STATISTICS
    bool           pad_square = true;    // there are touch controls to show or hide (not when only watching)
    StatsHudRect   row;                  // the row of squares this frame, folded or not (retroui's hud_squares.h)
    StatsHudRect   squares;              // what shows of it: all, or the arrow that opens it
    bool           folded = false;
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

// The level after `statistics`, never OFF (it would take the button away).
uint32_t remote_hud_next_level(uint32_t statistics);

// The finger on the card (ui->fingers), before the pad sees the fingers: one
// that goes down on it, off the pad's parts, has it (or its button) until it comes up. `pad`:
// the pad shown over the picture, in `frame`; nullptr: none.
void remote_hud_drag(RemoteHud* hud, const TouchUi* ui, const PadFrame* frame, const PadLayout* pad);

// The card over the picture (x, y, width, height, retro pixels). Nothing at OFF.
void remote_hud_draw_card(RemoteHud* hud, const TouchUi* ui, float x, float y, float width, float height);

// How many squares there are, without the arrow.
uint32_t remote_hud_square_count(const RemoteHud* hud);
// The squares, in hud->row: NavRequest::touch_controls (`touch_shown`:
// they show now), NavRequest::rotate, NavRequest::hud (show / hide the card), NavRequest::menu
// (the quick menu), NavRequest::fold_squares (the arrow) or none. `playing` false (EDIT LAYOUT): only drawn.
NavRequest remote_hud_draw_squares(const RemoteHud* hud, const TouchUi* ui, const StatsHudSquaresLook* look, bool touch_shown, bool playing);
