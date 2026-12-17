#pragma once

// Pairing from this phone: PAIR A DEVICE on the LAN, ENTER A CODE through a
// beacon, GENERATE PAIRING CODE, and a piccolo's request to pair with this
// phone (both on this phone's listener, which runs the whole time).
//
// PAIR A DEVICE's steps are multitap-net's NetPairTry (net_pair_flow.h, the
// same as piccolo's), held in hosts.pair: the start and the code typed go
// through here, which reaches NetClientService's client for it
// (NetPairLinkCalls); hosts_update gives the try that connection's events and
// times it out (5 minutes from the press). What stays piccoletto's is around
// it: the pick (held by address), the beacon, and what the app must act on
// (pairing_follow). GENERATE PAIRING CODE's steps are multitap-net's
// NetPairOffer (hosts.code), on a listener of the phone's own. The screen
// (pair_screen.h) and the browser's page only show them.
// (pairing.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "hosts.h"

// --- PAIR A DEVICE ------------------------------------------------------------

// What is picked in PAIR A DEVICE's list, held by what it is and not by its
// row: the list changes while it is shown (devices come and go), and a row
// kept as a number would come to mean another device, or turn ENTER A CODE
// (the row after the last device) into a device.
enum class PairPickKind
{
    none,
    device,   // the device at `address`
    code,     // ENTER A CODE
};

struct PairPick
{
    PairPickKind kind = PairPickKind::none;
    NetAddress   address;
};

struct Pairing
{
    PairPick    pick;                          // the list's selection, by what it is (pairing_pick_at)
    std::string beacon;                        // ENTER A CODE and GENERATE PAIRING CODE go through it
                                               // ("" = the default; a link's)
};

// What the try did since the app last looked that the one showing it must
// act on (piccolo's names).
enum class PairingFollowed
{
    nothing,
    code_wrong,   // checking went back to typing: the device shows a new one (the typed code goes)
    failed,       // back to the list (refused, failed or timed out): the selection and the typed code go
};

void pairing_reset(Pairing* pairing);
int32_t pairing_host_index(const Hosts* hosts);
PairPick pairing_pick_at(const Hosts* hosts, int32_t row);
int32_t pairing_pick_row(const Hosts* hosts, const PairPick* pick);
PairingFollowed pairing_follow(Hosts* hosts);
bool pairing_waiting(const Hosts* hosts);
bool pairing_start_with_device(Hosts* hosts, const NetFoundDevice* found, double now);
bool pairing_start_with_code(Hosts* hosts, double now);
bool pairing_submit_code(Hosts* hosts, const char* typed, const char* beacon);
void pairing_back_to_list(Hosts* hosts);

// hosts_update's part: the connection's events (under its lock) and the time-out (not)
void pairing_take_event(Hosts* hosts, const NetClientEvent* event, double now);
void pairing_expire(Hosts* hosts, double now);

// This phone's listener (always on: discovery, a piccolo's request, GENERATE PAIRING CODE)
bool pairing_listener_start(Hosts* hosts, const NetKeypair* identity);
void pairing_listener_stop(Hosts* hosts);
void pairing_listener_set_name(Hosts* hosts);

// GENERATE PAIRING CODE and a piccolo's request (hosts_show_code, pairing_end_shown: hosts.h)
void pairing_code_update(Hosts* hosts, double now);
bool pairing_request_up(const Hosts* hosts);
Str pairing_code_notice_text(const Hosts* hosts);
int32_t pairing_code_host_index(const Hosts* hosts);
