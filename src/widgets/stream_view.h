#pragma once

// REMOTE PLAY's picture: the newest frame the host streamed (hosts_take_frame,
// decoded on the network thread), uploaded to a texture in the core's own
// format (R5G6B5, A1R5G5B5 or B8G8R8A8: the CPU only copies, the texture unit
// expands it) and drawn with frontends-common's VideoOutput, with piccolo's
// picture settings (frontends-common's picture_settings.h: SETTINGS > REMOTE
// PLAY SCALING, MAX OFFSCREEN, FILTER, COLOR PROFILE): plain with the filter,
// or through shader stages: stage 0 = pass 0 for a COLOR PROFILE (its
// numbers, the other controls at rest), stage 1 = the chosen preset
// (librashader on Vulkan, when it loaded; SETTINGS > REMOTE PLAY SHADER) or,
// with pass 0 and no preset, the final scale for the filter. A preset
// replaces the filter.
//
// No queue: each frame of the app shows whatever came last, so the picture
// is never later than it has to be (a frame repeats or is skipped now and
// then, as the host's rate and the display's drift apart).
//
// Each frame of the app, in this order:
//   stream_view_update()   before the UI: takes a new frame, uploads it
//   stream_view_draw()     while building the UI (remote_play_screen)
//   stream_view_record()   after the UI, before presenting

#include <cstdint>
#include <string>
#include <vector>

#include "net_stream.h"
#include "picture_settings.h"
#include "shader_library.h"   // ShaderLibrary
#include "vhs_params.h"
#include "video_output.h"
#include "video_texture.h"

struct AppShell;
struct Hosts;
struct TouchUi;

struct StreamView
{
    VideoTexture         texture;            // in the stream's format (texture.format)
    std::vector<uint8_t> pixels;             // the newest frame (reused)
    uint32_t             width = 0;
    uint32_t             height = 0;
    FramePixelFormat     format = FramePixelFormat::rgb565;
    uint32_t             frame = 0;          // the host's loop number
    uint32_t             input = 0;          // uploaded this frame: our pad's state it ran with (0: none, or not told)
    NetStreamInfo        info;               // what it goes with
    bool                 has_picture = false;   // something was uploaded and can be drawn
    bool                 failed = false;     // the texture couldn't be made (logged once)
    // On screen (see the top): plain, or pass 0 in stage 0 and the preset or
    // the final scale in stage 1.
    VideoOutput          output;
    ViewportScaling      scaling = ViewportScaling::full;   // this frame's (stream_view_set_picture)
    double               max_offscreen = PICTURE_MAX_OFFSCREEN_DEFAULT;
    ViewportFilter       filter = ViewportFilter::sharp_bilinear;
    std::string          failed_preset;      // the chosen preset that failed (not retried until chosen again)
    uint32_t             profile_applied = PICTURE_COLOR_PROFILE_COUNT;   // stage 0's profile numbers (COUNT: none set)
    const ShaderLibrary* library = nullptr;  // nullptr / not loaded: no shaders on Vulkan (OpenGL ES needs none)
    bool                 drawn = false;      // this frame drew the picture (record it)
    float                shown_x = 0.0f;     // where, retro pixels (the VHS look's words go over it)
    float                shown_y = 0.0f;
    float                shown_width = 0.0f;
    float                shown_height = 0.0f;
    // The host's whole frame in there, window pixels: past the edges when the
    // picture is cropped to them (game_pointer.h).
    float                frame_x = 0.0f;
    float                frame_y = 0.0f;
    float                frame_width = 0.0f;
    float                frame_height = 0.0f;
    VhsParams            vhs = {};           // this frame's VHS look (held_connecting.h), under the preset
};

// The shader stages: `preset_path` the preset to run (a .slangp or .glpreset
// path; "" = none), `color_profile` the COLOR PROFILE (picture_settings.h's
// index; NONE: no pass 0), `filter` for the final scale after pass 0 when
// there's no preset, and `picture_folder` where pass 0 and the final scales are
// (the GPU path's: shaders/picture or shaders/picture/gl; "" = none there).
// Loads a stage (waits for the GPU) only when it changes: call it when one of
// these changes, not every frame. A preset that fails isn't tried again until
// it is chosen again.
void stream_view_set_shader(StreamView* view, const ShaderLibrary* library, AppShell* shell, const char* preset_path,
                            uint32_t color_profile, ViewportFilter filter, const char* picture_folder);

// This frame's SCALING, MAX OFFSCREEN and FILTER (the filter counts when no stage runs).
void stream_view_set_picture(StreamView* view, ViewportScaling scaling, double max_offscreen, ViewportFilter filter);

// Takes the newest frame (if one came) and uploads it.
void stream_view_update(StreamView* view, Hosts* hosts, AppShell* shell);

// Draws the picture filling (x, y, width, height), in retro pixels (the
// caller fitted it to the stream's aspect). False when there's nothing to draw yet.
bool stream_view_draw(StreamView* view, const TouchUi* ui, AppShell* shell, float x, float y, float width, float height);

// Records the picture's GPU work (after the upload, before presenting).
void stream_view_record(StreamView* view, AppShell* shell);

// Forgets the picture (leaving REMOTE PLAY): the next stream starts black.
void stream_view_clear(StreamView* view);

// Frees the texture (waits for the GPU).
void stream_view_destroy(StreamView* view, AppShell* shell);
