#pragma once

// piccoletto's own settings (settings/piccoletto.cfg), changed in SETTINGS.

#include <cstddef>
#include <cstdint>

#include "retro_ui.h"

struct SettingsFile;

// A device's name: up to 63 bytes, as piccolo's (multitap-net's NET_DEVICE_NAME_MAX).
constexpr int32_t PHONE_NAME_SIZE = 64;
constexpr int32_t BEACON_NAME_SIZE = 256;

enum class AppLanguage
{
    automatic,   // the system's, as piccolo's "auto"
    english,
    spanish,
    count,
};

// REMOTE PLAY's pacing (like Moonlight's): latency against smoothness. Only
// the choice is saved; what it sets (frames in flight, the picture queue) is
// the app's own and applied only while REMOTE PLAY is open.
enum class StreamPacing
{
    latency,    // always the newest picture, 1 frame in flight, the next frame starts late
    balanced,   // the newest picture, 2 frames in flight
    smooth,     // pictures in order, one per frame (a queue of up to 3), 2 frames in flight
    count,
};

struct PiccolettoSettings
{
    char          phone_name[PHONE_NAME_SIZE] = "MY PHONE";   // how piccolo shows this phone
    RetroUiTheme  theme           = RetroUiTheme::blue;
    AppLanguage   language        = AppLanguage::automatic;   // the screens' words (piccoletto_text.h)
    bool          vibrate         = true;                     // a short buzz on every press
    // The touch pad's opacities, percent 0..100 in steps of 5, piccolo's
    // (touch_pad_opacity / _border / _label / _background_opacity): its faces,
    // outlines, labels, and the theme's pad_background over the space the
    // picture leaves empty. The same in every layout (EDIT LAYOUT's FILL /
    // BORDER / LABELS / BACKGROUND). pad_look_set (touch_pad_look_set) false:
    // they follow the theme's levels (the app copies them in); true (changed
    // in SETTINGS or EDIT LAYOUT): they win for every theme.
    int32_t       pad_fill        = 20;
    int32_t       pad_border      = 50;
    int32_t       pad_labels      = 70;
    int32_t       pad_background  = 100;
    bool          pad_look_set    = false;
    StreamPacing  pacing          = StreamPacing::balanced;   // REMOTE PLAY's latency against smoothness
    char          beacon[BEACON_NAME_SIZE] = "";               // BEACON SERVER: "" = the default (piccolo's net_beacon)
    int32_t       shader          = 0;                        // REMOTE PLAY's shader (shader_presets.h; 0 = none)
    bool          shader_gl       = false;                    // `shader` is in the OpenGL ES list (set before loading
                                                              // from the GPU path; not saved)
};

// What a screen changed while it was drawn: `next` is the settings with it
// (the app starts it as a copy and sets it after the frame).
struct SettingsChange
{
    bool               changed = false;
    PiccolettoSettings next;
};

// `name` as this phone's, cut to the field at a character boundary (a
// multibyte UTF-8 character is never left in half).
void piccoletto_settings_set_name(PiccolettoSettings* settings, const char* name);

constexpr int32_t PAD_OPACITY_STEP = 5;   // SETTINGS' - / + (piccolo's step)

// What a pacing sets while REMOTE PLAY is open (app_stream.cpp applies it).
struct StreamPacingPlan
{
    uint32_t queue = 1;            // pictures kept waiting for their frame (1 = always the newest)
    uint32_t in_flight = 2;        // frames the renderer has in flight
    bool     start_late = false;   // the next frame starts when the last one was shown
    bool     host_delay = false;   // the host keeps its own frame delay (else its AUTO search)
};

// `usual_in_flight`: the renderer's own (FRAMES_IN_FLIGHT).
StreamPacingPlan stream_pacing_plan(StreamPacing pacing, uint32_t usual_in_flight);

void piccoletto_settings_load(PiccolettoSettings* settings, const SettingsFile* file);
void piccoletto_settings_save(const PiccolettoSettings* settings, SettingsFile* file);

// A language's key in piccoletto.cfg, which is also its code for lang/<code>.po:
// "auto", "en", "es".
const char* app_language_key(AppLanguage language);

// The language the screens show: LANGUAGE, with AUTO resolved to the
// system's first preferred language piccoletto has (English if none). Asks
// the system, which allocates: call it when the setting changes.
AppLanguage piccoletto_settings_language(const PiccolettoSettings* settings);
