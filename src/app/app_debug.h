#pragma once

// DEBUG's previews (as piccolo's MENU > DEBUG): each screen or card with
// example data, no host or device needed. The same list is --screen's.
// (app_debug.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "screens.h"

struct App;

int32_t debug_preview_count();
const char* debug_preview_label(int32_t index);
bool debug_preview_setup(App* app, const char* name, Screen* screen, bool* open_devices);
void debug_preview_clear(App* app);
void debug_preview_open(App* app, int32_t index);
NavRequest draw_debug(App* app, int32_t* picked);
