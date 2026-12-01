#pragma once

// Pairing from this phone: PAIR A DEVICE on the LAN, ENTER A CODE through a
// beacon, and GENERATE PAIRING CODE (a listener of its own while the code is
// up).
//
// And PAIR A DEVICE's steps as the phone's user goes through them (Pairing):
// the process PAIR's screen shows, without GUI. The app follows it once a
// frame while PAIR is open (pairing_follow) and tells it what was tapped;
// the screen (pair_screen.h) and the browser's page only show it.
// (pairing.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "hosts.h"

// --- PAIR A DEVICE's steps --------------------------------------------------

// As piccolo's (src/net/pairing.h there).
enum class PairDevicePhase
{
    list,       // DISCOVER DEVICES
    typing,     // TYPE THE CODE SHOWN ON ...
    checking,   // the code typed is being checked
    done,       // PAIRED WITH
};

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
    PairStatus  last     = PairStatus::idle;   // hosts.pair.status at the last follow (a failure goes back to the list)
    PairDevicePhase phase = PairDevicePhase::list;
    bool        internet = false;              // typing: ENTER A CODE (else a device on this network)
    double      since    = 0.0;                // typing / checking since (hosts_update's clock; 0 = not stamped yet):
                                               // NET_PAIR_WAIT_SECONDS later it gives up (PAIRING TIMED OUT)
    bool        timed_out = false;             // the last try gave up waiting
    std::string name;                          // typing: the device picked ("" = THE OTHER DEVICE)
    bool        has_host = false;              // done: the new host is known (host_key)
    uint8_t     host_key[NET_KEY_SIZE] = {};   // done: the new host, by its key (a place in hosts.known.list
                                               // moves when the list does: pairing_host_index)
    std::string beacon;                        // ENTER A CODE and GENERATE PAIRING CODE go through it
                                               // ("" = the default; a link's)
};

// What a follow changed that the one showing it must act on (piccolo's names).
enum class PairingFollowed
{
    nothing,
    code_wrong,   // checking went back to typing: the device shows a new one (the typed code goes)
    failed,       // back to the list (failed or timed out): the selection and the typed code go
};

void pairing_reset(Pairing* pairing);
int32_t pairing_host_index(const Pairing* pairing, const Hosts* hosts);
PairPick pairing_pick_at(const Hosts* hosts, int32_t row);
int32_t pairing_pick_row(const Hosts* hosts, const PairPick* pick);
PairingFollowed pairing_follow(Pairing* pairing, Hosts* hosts, double now);
void pairing_back_to_list(Pairing* pairing, Hosts* hosts);
void pairing_new_try(Pairing* pairing, Hosts* hosts);
bool pairing_start_with_device(Pairing* pairing, Hosts* hosts, int32_t row);   // a row of hosts_listed
void pairing_start_with_code(Pairing* pairing);
void pairing_submit_code(Pairing* pairing, Hosts* hosts, const char* typed);

// GENERATE PAIRING CODE
void pairing_code_update(Hosts* hosts, double now);

// The connection's event: the device shows its code
void pairing_code_asked(Hosts* hosts, const NetClientEvent* event);
