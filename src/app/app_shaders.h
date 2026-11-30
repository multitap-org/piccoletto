#pragma once

// REMOTE PLAY's slow-preset check: a preset just applied that is too slow
// for this phone asks KEEP / REVERT.
// (app_shaders.cpp; each function's comment is at its definition.)

#include "app.h"

double display_hz(App* app);
void measure_shader_check(App* app, bool drawing);
void shader_check_answer(App* app, ShaderCheckChoice choice);
