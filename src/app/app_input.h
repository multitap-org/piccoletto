#pragma once

// SDL's events, the real gamepad on the screens (navigation, the holds for
// HOME and the quick menu), and this phone's pad sent to the host.
// (app_input.cpp; each function's comment is at its definition.)

#include "app.h"

// Events
void handle_events(App* app);

// The real gamepad outside play
void update_gamepad_ui(App* app, uint64_t now_ms);

// The pad to the host
void send_pad(App* app);
