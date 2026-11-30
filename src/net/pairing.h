#pragma once

// Pairing from this phone: PAIR A DEVICE on the LAN, ENTER A CODE through a
// beacon, and GENERATE PAIRING CODE (a listener of its own while the code is
// up).
// (pairing.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// GENERATE PAIRING CODE
void code_update(Hosts* hosts);
void hosts_end_code(Hosts* hosts);
