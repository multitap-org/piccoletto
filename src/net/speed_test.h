#pragma once

// The speed test with the connected host (down, then up) and HOME's refresh,
// which connects, measures and leaves.
// (speed_test.cpp; each function's comment is at its definition.)

#include "hosts_parts.h"

// The test's steps
void speed_start(Hosts* hosts);
void speed_report(Hosts* hosts, const NetSpeedReport* report);
void speed_update(Hosts* hosts);
void speed_stop(Hosts* hosts);
