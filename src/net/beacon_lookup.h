#pragma once

// A beacon's addresses, looked up on a thread of its own (UDP hole punching;
// not in a browser), and what was waiting for them started when they come.
// (beacon_lookup.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

void use_beacon(Hosts* hosts, const std::string& beacon);
bool resolve_start(Hosts* hosts, const std::string& beacon);
void resolve_done(Hosts* hosts);
