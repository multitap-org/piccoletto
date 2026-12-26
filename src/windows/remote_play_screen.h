#pragma once

// REMOTE PLAY: the host's game on the phone, always as big as the screen
// allows for the stream's aspect (never assumed: 4:3, 8:7, 5:4, the DS's two
// screens...). Portrait: the picture across the top, the pad shrunk into the
// room left under it. When there isn't enough room (landscape, or a picture
// taller than wide in portrait) the pad becomes an overlay over the picture,
// see-through, movable and resizable (EDIT LAYOUT).
// The picture is the host's stream (stream_view.h); until it comes, its
// place says why (connecting, no game running, waiting) with the size and aspect.

#include <cstdint>

#include "hud_squares.h"
#include "localization.h"
#include "pad_editor.h"
#include "pad_layouts.h"
#include "remote_hud.h"
#include "screens.h"
#include "touch_ui.h"

struct AppShell;
struct StreamView;

// What the host streams (placeholder values until there's a stream).
struct RemoteStream
{
    int32_t     width  = 256;
    int32_t     height = 224;
    float       aspect = 4.0f / 3.0f;   // the picture's shape on screen (width / height)
    const char* aspect_label = "4:3";
    char        label[16] = {};         // the stream's aspect as text (aspect_label points here then)
    StreamView* view = nullptr;         // the picture (nullptr: the placeholder only)
    AppShell*   shell = nullptr;
    const char* status = nullptr;       // instead of the picture: why there's none ("NO GAME RUNNING"..., translated)
};

// `show_touch` false: the touch controls aren't drawn (a real gamepad is
// connected); EDIT LAYOUT still shows them. `hud`: the squares (at
// `place`, which EDIT LAYOUT changes) and the HUD card (remote_hud.h; hidden
// while editing), which a finger can move (hud->dropped: the app keeps its place).
NavRequest remote_play_screen_draw(const TouchUi* ui, const Localization* strings, bool show_touch, const RemoteStream* stream,
                                  PadLayouts* layouts, PadEditor* editor, HudSquaresPlace* place, RemoteHud* hud);

// Only the picture, as big as its shape allows in the whole screen (the
// browser, where the page draws the controls: web_shell.h). Nothing while
// there's no picture.
void remote_play_screen_draw_picture(const TouchUi* ui, const RemoteStream* stream);
