#pragma once

// piccoletto's own settings (settings/piccoletto.cfg), changed in SETTINGS.

#include <cstddef>
#include <cstdint>

#include "device_name.h"
#include "picture_settings.h"   // SCALING, FILTER, COLOR PROFILE: piccolo's, from frontends-common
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

// STATISTICS: how much the HUD card says, as piccolo's.
constexpr uint32_t STATISTICS_OFF = 0;
constexpr uint32_t STATISTICS_FPS = 1;
constexpr uint32_t STATISTICS_DETAILED = 2;   // who this phone is, the ping, the loss, the bitrate
constexpr uint32_t STATISTICS_TIMING = 3;     // and both sides' last second (stream_stats.h)
constexpr uint32_t STATISTICS_COUNT = 4;
constexpr uint32_t STATISTICS_POSITION_CUSTOM = 4;   // where it was dragged (after the four corners)
constexpr uint32_t STATISTICS_POSITION_COUNT = 5;

struct PiccolettoSettings
{
    char          phone_name[PHONE_NAME_SIZE] = "MY PHONE";   // how piccolo shows this phone
    char          user_name[NET_USER_NAME_SIZE] = {};         // NICKNAME: who plays, for the others ("": the phone's name)
    RetroUiTheme  theme           = RetroUiTheme::blue;
    // HD FONT (piccolo's ui_hd_font): picking a theme sets it to the theme's
    // (piccoletto_theme_pick), then it can be changed by hand. A file without
    // it (before HD FONT) follows the theme: hd_font_set false, not saved.
    bool          hd_font         = false;
    bool          hd_font_set     = false;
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
    // EDIT LAYOUT's SMOOTH, the user's in every theme (the pad's ROUNDING is in the layouts' file).
    bool          pad_smooth      = false;
    // The squares' look over REMOTE PLAY (EDIT LAYOUT's COMMON for them), percent, and
    // whether they are folded into their arrow (retroui's hud_squares.h).
    int32_t       buttons_fill     = 45;
    int32_t       buttons_border   = 35;
    int32_t       buttons_labels   = 100;
    int32_t       buttons_size     = 100;   // 50..200
    int32_t       buttons_rounding = 0;
    bool          squares_folded   = false;
    StreamPacing  pacing          = StreamPacing::balanced;   // REMOTE PLAY's latency against smoothness
    // REMOTE PLAY's HUD card (remote_hud.h), piccolo's STATISTICS and its
    // POSITION: STATISTICS_* above, and the corner (retroui's StatsHudCorner) or
    // CUSTOM. CUSTOM's place, for a wide screen [0] and an upright one [1]:
    // thousandths of the room the card can move in, from the left and the top.
    uint32_t      statistics          = 0;
    uint32_t      statistics_shown    = 2;   // the level the HUD square brings back (not OFF)
    uint32_t      statistics_position = 0;
    int32_t       statistics_x[2]     = {};
    int32_t       statistics_y[2]     = {};
    char          beacon[BEACON_NAME_SIZE] = "";               // BEACON SERVER: "" = the default (piccolo's net_beacon)
    // REMOTE PLAY's picture: piccolo's SCALING, INTEGER (AUTO): MAX OFFSCREEN,
    // FILTER and COLOR PROFILE (indices into frontends-common's
    // picture_settings.h lists; the percent on its 0.5 steps). The filter
    // only counts without a shader preset (a preset replaces it).
    uint32_t      scaling         = PICTURE_SCALING_DEFAULT;
    double        max_offscreen   = PICTURE_MAX_OFFSCREEN_DEFAULT;
    uint32_t      filter          = PICTURE_FILTER_DEFAULT;
    uint32_t      color_profile   = PICTURE_COLOR_PROFILE_NONE;
    int32_t       shader          = 0;                        // REMOTE PLAY's shader (shader_presets.h; 0 = none)
    bool          shader_gl       = false;                    // `shader` is in the OpenGL ES list (set before loading
                                                              // from the GPU path; not saved)
    // FIRST START was finished (START): shown once, at a plain start while
    // false. A piccoletto.cfg from before it (one with a phone_name and no
    // first_start_done) counts as done: existing installs never see it.
    bool          first_start_done = false;
};

// MAX OFFSCREEN moved by `steps` steps (- / +), kept in its range and on its steps.
double piccoletto_settings_step_offscreen(double percent, int32_t steps);

// STATISTICS changed: OFF keeps the level for the HUD square and the quick menu.
void piccoletto_settings_set_statistics(PiccolettoSettings* settings, uint32_t statistics);
// OFF, or the last level again.
void piccoletto_settings_toggle_statistics(PiccolettoSettings* settings);
// The HUD card was dragged to (x, y), shares (0..1) of the room it can move in:
// CUSTOM. From a corner, the other way up stays in that corner (as piccolo's).
void piccoletto_settings_set_statistics_spot(PiccolettoSettings* settings, bool upright, float x, float y);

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
// NICKNAME, cut to the typed names' characters.
void piccoletto_settings_set_user_name(PiccolettoSettings* settings, const char* name);

// This device's own name, no app suffix (frontends-common's
// net_device_default_name, at most NET_DEVICE_NAME_TYPED_MAX characters):
// the host name on the desktop, the device's name on Android (the model if
// it has none), the browser's name in the browser; else MY PHONE. What a
// never named phone is called, and what an empty name at FIRST START's START
// goes back to.
void piccoletto_settings_default_name(char* out, size_t size);

// FIRST START is shown at this start: not done yet, piccoletto opened plainly
// (a link, piccoletto:// or a guest link, goes straight to its screen; the
// first start waits for the next plain start), and its settings could be
// read (an unreadable piccoletto.cfg is never saved over, so it would come
// back every time).
bool piccoletto_settings_first_start_shown(const PiccolettoSettings* settings, bool opened_with_link, bool settings_unreadable);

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
