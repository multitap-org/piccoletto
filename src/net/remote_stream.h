#pragma once

// REMOTE PLAY's side of the connection: asking for the stream, its tuning,
// its frames and counts, the host's game (running, headless, paused).
// (remote_stream.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// Tuning
void remote_stream_send_tuning(Hosts* hosts);
