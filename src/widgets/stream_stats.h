#pragma once

// Which side holds REMOTE PLAY's stream back (Andrés, 2026-12-17: one look
// tells whether the host or the network is the limit), from both sides' last
// second. STATISTICS at TIMING says it (remote_hud.h), and so does the web page.

#include "pad_link.h"

enum class StreamLimit
{
    unknown,    // not enough to tell (no host numbers yet)
    none,       // the game's own rate arrives
    host,       // the game runs below its rate there (or the host's thread falls behind)
    network,    // frames the host sent don't arrive, or WebRTC holds them back
};

// `game_fps`: the rate the game should run at (the stream's info; 60 when unknown).
StreamLimit stream_stats_limit(const PadLink* link, double game_fps);
