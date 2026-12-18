#pragma once

// REMOTE PLAY's STATS (Andrés, 2026-12-17: one look tells whether the host or
// the network is the limit): a small see-through panel at the top, centered, with
// both sides' last second. This device: the whole frames that arrived, the
// decoding time, the round trip, frames lost on the way and frames dropped
// before they were shown. The host (its stream_stats; an older piccolo sends
// none): the game's own rate there, the frames it sent us, its coding time
// and the frames it had and didn't send. Then which side holds it back.
// Toggled by the quick menu's SHOW STATS / HIDE STATS (kept in the settings);
// MENU > DEBUG > REMOTE PLAY STATS shows it with example numbers.

#include <cstdint>

#include "localization.h"
#include "pad_link.h"
#include "touch_ui.h"

// Which side holds the stream back, from the numbers.
enum class StreamLimit
{
    unknown,    // not enough to tell (no host numbers yet)
    none,       // the game's own rate arrives
    host,       // the game runs below its rate there (or the host's thread falls behind)
    network,    // frames the host sent don't arrive, or WebRTC holds them back
};

// `game_fps`: the rate the game should run at (the stream's info; 60 when unknown).
StreamLimit stream_stats_limit(const PadLink* link, double game_fps);

// Draws the panel at the top, centered, under `top` (retro pixels).
void stream_stats_draw(const TouchUi* ui, const Localization* strings, const PadLink* link, double game_fps, float top);
