#pragma once

// A real gamepad connected to the phone (Bluetooth, USB, a handheld's own
// controls): it's played as well as the touch pad (Andrés). On GAMEPAD its
// presses light the pad's parts; on REMOTE PLAY the touch controls hide
// while one is connected (unless shown from the ☰ sheet). Sending its input
// to the host comes with the network.
//
// Every connected gamepad counts, their presses together. Devices SDL takes
// for gamepads that aren't are left out: the known ones by SDL's ignore list
// (the SHIELD's "virtual-search"), any without face buttons here. The same ones drive ImGui's gamepad navigation on the other
// screens (app_input.cpp hands them to the ImGui backend). Mapped by
// position to piccolo's pad picture (SNES names): A right, B bottom, X top,
// Y left; HOTKEY is the guide button.

#include <cstddef>
#include <cstdint>

#include "input_bindings.h"

struct SDL_Gamepad;
union SDL_Event;

constexpr int32_t REAL_GAMEPAD_MAX = 4;

struct RealGamepad
{
    SDL_Gamepad* open[REAL_GAMEPAD_MAX] = {};
    uint32_t     instance[REAL_GAMEPAD_MAX] = {};   // SDL_JoystickID of each
    int32_t      count   = 0;
    uint32_t     buttons = 0;          // SDL_GamepadButton bits, read by real_gamepad_update()
    uint32_t     pressed = 0;          // the ones that went down since the last update
    bool         changed = false;      // gamepads came or went (the caller clears it)
    float        left_x  = 0.0f;       // sticks, -1..1
    float        left_y  = 0.0f;
    float        right_x = 0.0f;
    float        right_y = 0.0f;
    float        left_trigger  = 0.0f; // 0..1
    float        right_trigger = 0.0f;
    InputBindingSet keyboard = {};     // piccolo's default keys (real_gamepad_keyboard_retropad)
    bool         keyboard_ready = false;
};

// Gamepads coming and going (SDL_EVENT_GAMEPAD_ADDED / _REMOVED).
void real_gamepad_event(RealGamepad* pads, const SDL_Event* event);
// Reads every open gamepad's state, once a frame.
void real_gamepad_update(RealGamepad* pads);
void real_gamepad_close(RealGamepad* pads);

bool real_gamepad_connected(const RealGamepad* pads);

// The name the first gamepad has on the button that picks on the screens
// (the bottom one, ImGui's activate): as the pad labels it ("A" on an Xbox
// pad, "B" on a Nintendo one, the cross on a PlayStation one); "A" with none.
void real_gamepad_accept_label(const RealGamepad* pads, char* out, size_t size);

struct RetroPad;

// The real gamepads as a RetroPad, by position (SNES names: A right, B
// bottom, X top, Y left; BACK is SELECT; triggers past half are L2 / R2).
void real_gamepad_retropad(const RealGamepad* pads, RetroPad* pad);

// A button (SDL_GamepadButton) down on any gamepad now / gone down since the last update.
// The keyboard as a RetroPad, with piccolo's default keys (frontends-common's
// input_default_keyboard_bindings): arrows, X = A, Z = B, S = X, A = Y,
// Q W = L R, E R = L2 R2, Enter = START, Right Shift = SELECT. Empty while
// `typing` (a text field has the keys).
void real_gamepad_keyboard_retropad(RealGamepad* pads, bool typing, RetroPad* pad);

bool real_gamepad_held(const RealGamepad* pads, int32_t button);
bool real_gamepad_pressed(const RealGamepad* pads, int32_t button);
