#pragma once

// REMOTE PLAY's whole latency, measured (Andrés, 2026-12-19: "sería la latencia
// total incluido red"): from reading the pad here to the picture that answers
// it being shown here. In between: the network there, the host's wait for its
// next frame, the game, coding, the network back, decoding and this screen.
//
// Each pad state sent has a number, and the host says which one a frame ran
// with (frontends-common net_stream.h's input packet), so this device's clock
// alone measures it. An older host doesn't say: no latency then. Not in it:
// the screen's own delay, and frames the game itself takes to react.
//
// Pure, for the tests: the caller gives the times (SDL_GetTicksNS()).

#include <cstdint>

constexpr uint32_t STREAM_LATENCY_KEPT = 256;   // pad states and samples: over a second of both at 240 Hz
constexpr uint32_t STREAM_LATENCY_COLUMNS = 60;  // the graph's (retroui's stats_hud.h draws it)

struct StreamLatency
{
    // The pad states sent, by number.
    uint32_t sent_number[STREAM_LATENCY_KEPT] = {};   // 0: none
    uint64_t sent_ns[STREAM_LATENCY_KEPT] = {};
    uint32_t last_input = 0;    // the one the last sample came from
    // The samples, a ring (next: the oldest once full).
    uint64_t shown_ns[STREAM_LATENCY_KEPT] = {};
    float    ms[STREAM_LATENCY_KEPT] = {};
    uint32_t next  = 0;
    uint32_t count = 0;
};

// The pad, read at `read_ns`, went as state `number` (0: it didn't go).
void stream_latency_sent(StreamLatency* latency, uint32_t number, uint64_t read_ns);

// A picture was shown at `now_ns`; `input`: the state its frame ran with (0: not
// told). A state's first frame counts: the next ones with it only show it older.
void stream_latency_shown(StreamLatency* latency, uint32_t input, uint64_t now_ns);

// The middle one of the last second's samples (one hiccup doesn't move it), ms; 0: none.
float stream_latency_middle(const StreamLatency* latency, uint64_t now_ns);

// The last second's samples in a graph's columns, oldest first, each the longest in its part; 0: none there.
void stream_latency_columns(const StreamLatency* latency, uint64_t now_ns, float columns[STREAM_LATENCY_COLUMNS]);
