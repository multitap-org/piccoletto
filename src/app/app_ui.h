#pragma once

// One frame of piccoletto's own screens: the screen that is up and what is
// drawn over it (the pause strip, the guest's and watcher's cards, DEVICES,
// the quick menu, KEEP / REVERT).
// (app_ui.cpp; each function's comment is at its definition.)

#include "app.h"

// The frame
void draw_screen(App* app);
