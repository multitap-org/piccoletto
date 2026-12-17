#pragma once

// The connection to the host as the pads' status shows it: Hosts fills it
// (hosts_pad_link), the app adds the stream's last second, the screens draw it.

#include <cstdint>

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
    bool      headless = false; // GO HEADLESS: this phone has the game
    // ready, but nothing has come from the host for this long (ms; 0 = it's
    // heard): from NET_SESSION_SILENT_MS the modes show CONNECTING held with
    // a countdown to NET_SESSION_HOLD_MS (held_connecting.h).
    uint32_t  silent_ms = 0;
};
