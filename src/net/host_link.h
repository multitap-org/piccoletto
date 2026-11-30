#pragma once

// The connection to one host: connecting (the LAN first, then its beacon),
// what happens when it is ready, leaving, FORGET on both sides, and the
// connection as the pads' status shows it.
// (host_link.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// Leaving
void hosts_disconnect(Hosts* hosts);

// Connecting
bool client_busy(const Hosts* hosts);
bool start_connect(Hosts* hosts, int32_t index);
bool connect_locked(Hosts* hosts, int32_t index);

// Ready
void on_ready(Hosts* hosts, const NetClientEvent* event, NetAddress address);
