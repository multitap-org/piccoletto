#pragma once

// REMOTE PLAY's slow-preset check: a preset just applied that is too slow
// for this phone asks KEEP / REVERT.
// (app_shaders.cpp; each function's comment is at its definition.)

#include <cstdint>
#include <string>

#include "picture_settings.h"
#include "shader_check.h"
#include "shader_check_view.h"   // ShaderCheckChoice
#include "shader_library.h"

struct App;

struct AppShaders
{
    ShaderLibrary  library = {};   // librashader, when it's there (REMOTE PLAY SHADER)
    std::string    presets_folder;           // the GPU path's presets: shaders/presets (Vulkan) or shaders/gl
    int32_t        applied = -1;   // the preset index stream_view has (-1 = none asked yet)
    // The COLOR PROFILE and FILTER stream_view's stages were set for (pass 0,
    // the final scale; picture_settings.h's indices), and where those shaders
    // are: shaders/picture (Vulkan) or shaders/picture/gl, "" = not shipped.
    uint32_t       profile_applied = PICTURE_COLOR_PROFILE_NONE;
    uint32_t       filter_applied = PICTURE_FILTER_DEFAULT;
    std::string    picture_folder;
    // A preset just applied that's too slow for this phone asks KEEP / REVERT
    // (frontends-common's shader_check, retroui's sheet). REVERT goes back to
    // the last preset that was fine (`kept`: the one before the first
    // of a run of changes).
    ShaderCheck    check = {};
    uint64_t       check_asked_ms = 0;
    int32_t        kept = 0;
    bool           reverted = false;   // the next change is REVERT's: not checked again
    std::string    path;           // its file
};

void measure_shader_check(App* app, bool drawing);
void shader_check_answer(App* app, ShaderCheckChoice choice);
void shader_check_end(App* app);
