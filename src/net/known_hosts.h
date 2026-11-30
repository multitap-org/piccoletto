#pragma once

// The paired hosts: the list the screens show (Hosts::known, a mirror of the
// client's trust list) and what hosts.cfg keeps of each by its key (address,
// beacon, speeds).
// (known_hosts.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// hosts.cfg
bool same_address(NetAddress a, NetAddress b);
void write_info(Hosts* hosts, const KnownHost* host);
void forget_info(Hosts* hosts, const uint8_t* key);

// The list
void rebuild_known(Hosts* hosts);
void refresh_known(Hosts* hosts, bool may_rebuild);
void known_removed(Hosts* hosts, int32_t removed);
void forget_here(Hosts* hosts, int32_t index);
