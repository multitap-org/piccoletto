#pragma once

// REMOTE PLAY's picture: the pacing, the preset applied, the newest frame,
// the stream's last second for the pads' status.
// (app_stream.cpp; each function's comment is at its definition.)

#include "app.h"

// The stream each frame
void update_stream(App* app);

// The pads' status
PadLink current_link(App* app);
