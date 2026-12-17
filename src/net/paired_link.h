#pragma once

// The paired links: a quiet connection to every paired host on the LAN (FORGET,
// what it lets this phone use, ONLINE; RECONNECTING a second after it stops
// answering, OFFLINE 30 s later), and REMOTE from its beacon's presence. (paired_link.cpp; each function's comment is at
// its definition.)

#include "hosts_parts.h"

void paired_link_start(Hosts* hosts, const NetKeypair* identity);
void paired_link_stop(Hosts* hosts);
void paired_link_update(Hosts* hosts);
void paired_link_set_name(Hosts* hosts, const char* phone_name);
