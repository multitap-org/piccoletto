#pragma once

// The connection to one host: connecting (the LAN first, then its beacon),
// what happens when it is ready, leaving, FORGET on both sides, and the
// connection as the pads' status shows it.
// (host_link.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// Leaving
void hosts_disconnect(Hosts* hosts);

// Connecting
bool host_link_busy(const Hosts* hosts);
// The name the next connection says (under the lock): a guest joins as the
// player, by USERNAME when there is one (the host's list of guests and its
// messages say it); pairing and paired devices, always DEVICE NAME.
void host_link_set_name(Hosts* hosts, bool guest);
bool host_link_start(Hosts* hosts, int32_t index);
bool host_link_connect_locked(Hosts* hosts, int32_t index);

// What the connection reported (hosts_update, under the lock; `pairing`: PAIR
// A DEVICE's try had the client for this event)
void host_link_ready(Hosts* hosts, const NetClientEvent* event, bool pairing);
void host_link_unpaired(Hosts* hosts);
void host_link_caps(Hosts* hosts, const NetClientEvent* event);
void host_link_refused(Hosts* hosts, const NetClientEvent* event, bool pairing);
void host_link_closed(Hosts* hosts, const NetClientEvent* event);
void host_link_update(Hosts* hosts, double now);
