#pragma once

// This phone's pad and the port it plays on, and DEVICES (who plays on the
// host's ports, moving one).
// (host_ports.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// DEVICES
void send_devices_request(Hosts* hosts);
