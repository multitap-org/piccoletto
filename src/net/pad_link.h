#pragma once

// The connection to the host as the pads' status shows it: Hosts fills it
// (hosts_pad_link), the app adds the stream's last second, the screens draw it.

#include <cstdint>

#include "stream_latency.h"   // STREAM_LATENCY_COLUMNS

// What the pads' status shows of the connection to the host.
enum class LinkShown
{
    offline,
    connecting,
    ready,       // with a ping
};

struct PadLink
{
    LinkShown state   = LinkShown::offline;
    uint32_t  ping_ms = 0;      // round trip
    float     loss    = 0.0f;   // packets lost, 0..1
    // REMOTE PLAY: the stream over the last second.
    bool      streaming = false;
    uint32_t  fps = 0;          // frames that arrived whole
    uint32_t  kbps = 0;         // what the stream took
    uint32_t  lost = 0;         // frames lost
    uint32_t  audio_gaps = 0;   // lost audio filled in
    int32_t   delay_ms = -1;    // the host's frame delay for the stream (-1 = not known)
    bool      headless = false; // HEADLESS MODE: this phone has the game
    // REMOTE PLAY's STATS (stream_stats.h): this side's last second...
    uint32_t  decode_us = 0;    // decoding a frame, on average
    uint32_t  not_shown = 0;    // whole frames dropped before they were shown (the queue was past its depth)
    // ... the whole latency, from the pad to the picture (stream_latency.h): its middle, 0 = not known, and its graph...
    float     latency_ms = 0.0f;
    float     latency_columns[STREAM_LATENCY_COLUMNS] = {};
    // ... and the host's (its stream_stats, a second old at most; host_known false from an older host).
    bool      host_known = false;
    uint32_t  host_game_fps_100 = 0;   // the game's rate there (frames handed to the stream)
    uint32_t  host_coded_fps_100 = 0;
    uint32_t  host_code_us = 0;        // coding a frame, on average
    uint32_t  host_skipped = 0;        // frames the host had and didn't send us (replaced, held, too big)
    uint32_t  host_sent_fps_100 = 0;   // frames it sent us
    uint32_t  host_pending = 0;        // bytes WebRTC held for us there (0 on the LAN)
    // ready, but nothing has come from the host for this long (ms; 0 = it's
    // heard): from NET_SESSION_SILENT_MS the modes show CONNECTING held with
    // a countdown to NET_SESSION_HOLD_MS (held_connecting.h).
    uint32_t  silent_ms = 0;
};
