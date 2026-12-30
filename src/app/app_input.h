#pragma once

// SDL's events, the real gamepad on the screens (navigation, the holds for
// HOME and the quick menu), and this phone's pad sent to the host.
// (app_input.cpp; each function's comment is at its definition.)

#include <cstdint>

#include "game_pointer.h"
#include "haptics.h"
#include "input_hold.h"
#include "real_gamepad.h"
#include "retropad.h"
#include "touch_fingers.h"
#include "touch_ui.h"

struct App;

// Whether REMOTE PLAY shows the touch controls.
enum class TouchControls
{
    automatic,   // while no real gamepad is connected
    shown,
    hidden,
};

struct AppInput
{
    InputHold      start_hold = {};   // the pads: holding START opens the quick menu
    InputTapHold   headless_hold = {};   // HEADLESS MODE's card: START held on any of the pads (send_pad)
    InputHold      back_hold = {};              // the pads: holding BACK goes to HOME
    TouchFingers   fingers    = {};   // every finger, for the pads
    TouchFocus     focus      = {};   // the gamepad's focus this frame (SETTINGS scrolls to it)
    RetroPad       touch_pad  = {};   // the touch pad's parts held this frame (pad_layout_draw)
    GamePointer    pointer    = {};   // the finger or mouse on REMOTE PLAY's picture, for the game
    RetroPad       gamepad_pad = {};  // what the real gamepads hold, as a RetroPad (lights the pads' parts)
    bool           join_sent  = false;   // START was tapped for this connection (the pad joins a port)
    int32_t        start_frames = 0;     // frames START is still held for that tap
    Haptics        haptics    = {};   // VIBRATE ON PRESS
    RealGamepad    gamepad    = {};   // gamepads connected to the phone
    TouchControls  touch_controls = TouchControls::automatic;   // REMOTE PLAY's: shown, hidden or by the gamepad
    bool           gamepad_there = false;   // a gamepad was connected last frame (touch_controls_follow)
    uint64_t       read_ns = 0;       // when this frame's events were read (SDL_GetTicksNS())
    uint32_t       web_pad_last = 0;  // the HTML pad's bits last frame (its QUICK button opens the menu once)
};

// Events
void handle_events(App* app);

// REMOTE PLAY's touch controls
void touch_controls_follow(App* app);
bool touch_controls_shown(const App* app);
void touch_controls_toggle(App* app);

// The real gamepad outside play
void update_gamepad_ui(App* app, uint64_t now_ms);

// The pad to the host
void send_pad(App* app, double now);
