#pragma once

// Hosts found on the LAN: asking, what answered, and the ones PAIR can list.
// (discovery.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// Asking and what answered
void discover(Hosts* hosts, double now);
void found_match_known(Hosts* hosts);
