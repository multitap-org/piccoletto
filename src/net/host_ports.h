#pragma once

// This phone's pad and the port it plays on, and DEVICES (who plays on the
// host's ports, moving one).
// (host_ports.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// DEVICES
void host_ports_request(Hosts* hosts);

// The host's messages, the connection coming and going
bool host_ports_message(Hosts* hosts, const NetClientEvent* event);
void host_ports_link_ready(Hosts* hosts);
void host_ports_request_controllers(Hosts* hosts);
void host_ports_update(Hosts* hosts, double now);
void host_ports_forget_devices(Hosts* hosts);
