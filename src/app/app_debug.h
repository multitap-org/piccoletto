#pragma once

// DEBUG's previews (as piccolo's MENU > DEBUG): each screen or card with
// example data, no host or device needed. The same list is --screen's.
// (app_debug.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "screens.h"

struct App;
struct PadLink;

// What a preview opens over its screen.
enum class PreviewOverlay
{
    none,
    devices,      // DEVICES
    quick_menu,   // the pads' quick menu
};

int32_t debug_preview_count();
const char* debug_preview_label(int32_t index);
bool debug_preview_setup(App* app, const char* name, Screen* screen, PreviewOverlay* overlay);
void debug_preview_open_overlay(App* app, PreviewOverlay overlay);
void debug_preview_clear(App* app);

// MENU > DEBUG > REMOTE PLAY: STATISTICS's example numbers (a slow host).
void debug_stream_stats(PadLink* link);

// MENU > DEBUG > REMOTE PLAY: HUD ...: the HUD card shown with one level's
// example numbers (the square's tone follows them).
enum class HudPreview
{
    none,
    good,    // 4 white bars
    worse,   // 3 amber
    bad,     // red, with lost frames and audio gaps
};
void debug_hud_link(HudPreview preview, PadLink* link);
void debug_preview_open(App* app, int32_t index);
NavRequest draw_debug(App* app, int32_t* picked);
