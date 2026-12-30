#pragma once

// A guest link: setting and clearing it (hosts.h), and what its host tells a guest.
// (guest_link.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

bool guest_link_message(Hosts* hosts, const NetClientEvent* event);
void guest_link_update(Hosts* hosts, double now);
