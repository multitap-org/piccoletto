#pragma once

// The paired hosts: the list the screens show (Hosts::known, a mirror of the
// client's trust list, which also keeps each one's address and beacon) and
// what hosts.cfg keeps of each by its key (how it was last reached, speeds).
// (known_hosts.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// hosts.cfg
bool known_hosts_same_address(NetAddress a, NetAddress b);
void known_hosts_write_info(Hosts* hosts, const KnownHost* host);
void known_hosts_forget_info(Hosts* hosts, const uint8_t* key);
void known_hosts_set_last(Hosts* hosts, const KnownHost* host);
void known_hosts_move_reach(Hosts* hosts, const char* trust_path);

// The list
void known_hosts_rebuild(Hosts* hosts);
void known_hosts_refresh(Hosts* hosts, bool may_rebuild);
void known_hosts_removed(Hosts* hosts, int32_t removed);
