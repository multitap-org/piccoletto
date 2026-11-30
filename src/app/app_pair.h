#pragma once

// PAIR's glue: what its screen shows (from hosts.pair and hosts.code), what
// its taps do, the example steps for testing, SEND CODE.
// (app_pair.cpp; each function's comment is at its definition.)

#include "app.h"

// Words for a device
const char* kind_label(NetAppKind kind);

// PAIR's view
void pair_view(App* app, PairView* view, PairLists* lists);

// PAIR's taps
NavAction pair_tap(App* app, PairTap tap, int32_t found_count);

// Drawing
void pair_example(App* app, PairView* view);
NavAction draw_pair(App* app);
