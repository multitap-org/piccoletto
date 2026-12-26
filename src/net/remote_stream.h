#pragma once

// REMOTE PLAY's side of the connection: asking for the stream, its tuning,
// its frames and counts, the host's game (running, headless, paused).
// (remote_stream.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// Tuning
void remote_stream_send_tuning(Hosts* hosts);
// USERNAME
void remote_stream_send_user_name(Hosts* hosts);

// The host's messages, the connection coming and going
bool remote_stream_message(Hosts* hosts, const NetClientEvent* event);
void remote_stream_link_ready(Hosts* hosts);
