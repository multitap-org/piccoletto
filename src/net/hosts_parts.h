#pragma once

// What the files that make up hosts (src/net/) share among themselves: the
// includes and the constants. The public side is hosts.h.

#include "hosts.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_platform.h>

#include "net_beacon.h"      // NET_BEACON_DEFAULT_SERVER
#include "net_pair_link.h"
#include "net_pairing.h"
#include "net_settings.h"
#include "net_signal.h"
#include "retropad.h"

// hosts.cpp: what the connected host told us goes (ready, closed, left).
void hosts_forget_state(Hosts* hosts);

// Discovery: a broadcast (and a unicast to every paired host's last address,
// for networks that drop broadcasts) this often; a host that stops answering
// is gone after a few missed rounds.
constexpr double DISCOVERY_SECONDS = 2.0;
constexpr double FOUND_SECONDS     = 7.0;

// Speed test (net_probe --speedtest's steps): one second per rate, rising
// until the loss passes 2%, down then up. A report that doesn't come within
// a few seconds ends that direction as a rate too high (see speed_test_update).
static const uint32_t SPEED_RATES_KBPS[] = {5000, 10000, 20000, 50000, 100000, 200000};
constexpr uint32_t SPEED_RATE_COUNT = sizeof(SPEED_RATES_KBPS) / sizeof(SPEED_RATES_KBPS[0]);
constexpr uint32_t SPEED_TEST_MS    = 1000;
constexpr double   SPEED_MAX_LOSS   = 0.02;
constexpr double   SPEED_REPORT_WAIT_SECONDS = 4.0;
// How long a pairing step waits, as piccolo's (PAIRING_WAIT_MS, src/net/pairing.h
// there): PAIR A DEVICE's typing / checking, and GENERATE PAIRING CODE once a
// device typed it, for its user to tick what it grants. 5 minutes (the shown
// code's own life too, NET_ACCESS_REQUEST_SECONDS). One constant in multitap-net
// later (NET_PAIR_WAIT_SECONDS, session library-structure).
constexpr double   PAIR_WAIT_SECONDS = 5.0 * 60.0;
// The ping is read this often (Andrés: every 5 s, on both sides).
constexpr double   STATS_SECONDS = 5.0;
