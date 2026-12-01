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

// Discovery: a broadcast (and a unicast to every paired host's last address,
// for networks that drop broadcasts) this often; a host that stops answering
// is gone after a few missed rounds.
constexpr double DISCOVERY_SECONDS = 2.0;
constexpr double FOUND_SECONDS     = 7.0;
constexpr size_t PAIR_HOST_TEXT    = 64;    // a typed address

// Speed test (net_probe --speedtest's steps): one second per rate, rising
// until the loss passes 2%, down then up. A report that doesn't come within
// a few seconds ends that direction as a rate too high (see speed_update).
static const uint32_t SPEED_RATES_KBPS[] = {5000, 10000, 20000, 50000, 100000, 200000};
constexpr uint32_t SPEED_RATE_COUNT = sizeof(SPEED_RATES_KBPS) / sizeof(SPEED_RATES_KBPS[0]);
constexpr uint32_t SPEED_TEST_MS    = 1000;
constexpr double   SPEED_MAX_LOSS   = 0.02;
constexpr double   SPEED_REPORT_WAIT_SECONDS = 4.0;
// GENERATE PAIRING CODE: once a device typed the code, how long its user
// has to tick what it grants (its DONE) before PAIR gives up. As piccolo's
// pairing steps (PAIRING_WAIT_MS, src/net/pairing.h there): 5 minutes.
constexpr double   CODE_CHOSEN_SECONDS = 5.0 * 60.0;
// The ping is read this often (Andrés: every 5 s, on both sides).
constexpr double   STATS_SECONDS = 5.0;
