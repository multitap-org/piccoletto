#pragma once

// REMOTE PLAY's picture: the pacing, the preset applied, the newest frame,
// the stream's last second for the pads' status.
// (app_stream.cpp; each function's comment is at its definition.)

#include "held_connecting.h"
#include "net_client_service.h"
#include "pad_link.h"
#include "remote_play_screen.h"
#include "stream_latency.h"
#include "stream_view.h"

struct App;

struct AppStream
{
    RemoteStream   shape     = {};   // the stream's shape (placeholder until there's one)
    StreamView     view = {};  // REMOTE PLAY's picture
    NetClientStreamStats last = {};   // the stream's counts a second ago
    NetClientStreamStats logged = {};  // the counts at the last "Stream (piccoletto)" log line
    double               logged_at = 0.0;
    double         sampled = 0.0;     // when they were taken
    PadLink        rates = {};        // the last second's fps, rate, losses, latency
    StreamLatency  latency = {};      // from the pad to the picture (stream_latency.h)
    // CONNECTING when the host moves us to another console.
    uint32_t       console_changes = 0;   // hosts' count already played
    // CONNECTING on entering a mode, RECONNECTING while the host is silent,
    // over GAMEPAD and REMOTE PLAY (held_connecting.h).
    HeldConnecting held = {};
    // Noise out of a mode (leave_mode), then HOME.
    bool           leaving = false;
    uint64_t       leaving_start_ms = 0;
};

// What draws: VULKAN, OPENGL ES, WEBGL (names: not translated)
const char* app_renderer_name(const App* app);

// The display
double display_hz(App* app);

// The stream each frame
void update_stream(App* app);

// The pads' status
PadLink current_link(App* app);
