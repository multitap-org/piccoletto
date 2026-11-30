#pragma once

// piccoletto's state: one App, owned by main and handed to every app_*.cpp.

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#if defined(SDL_PLATFORM_EMSCRIPTEN)
#include <emscripten/emscripten.h>
#endif
#if defined(SDL_PLATFORM_ANDROID)
#include <jni.h>
#endif

#include "imgui.h"
#include "imgui_impl_sdl3.h"

#include "app_loop.h"
#include "app_paths.h"
#include "app_settings.h"
#include "app_assets.h"
#include "app_icon.h"
#include "app_shell.h"
#include "app_storage.h"
#include "ports_overlay.h"
#include "gamepad_screen.h"
#include "haptics.h"
#include "input_hold.h"
#include "home_screen.h"
#include "hosts.h"
#include "host_fs.h"
#include "build_target.h"
#include "net_build.h"
#include "quick_menu.h"
#include "pad_editor.h"
#include "pad_layouts.h"
#include "pair_screen.h"
#include "piccoletto_version.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"
#include "real_gamepad.h"
#include "retropad.h"
#include "remote_play_screen.h"
#include "retro_ui.h"
#include "screens.h"
#include "settings_file.h"
#include "settings_screen.h"
#include "shader_check.h"
#include "shader_check_view.h"
#include "shader_presets.h"
#include "stream_view.h"
#include "touch_fingers.h"
#include "touch_ui.h"
#include "web_shell.h"

struct App
{
    AppShell       shell      = {};
    TouchUi        ui         = {};
    Screen         screen     = Screen::home;
    bool           menu_open = false;   // the quick menu over GAMEPAD / REMOTE PLAY
    QuickMenu      quick_menu = {};
    InputHold      start_hold = {};   // the pads: holding START opens the quick menu
    bool           devices_open = false; // DEVICES over GAMEPAD / REMOTE PLAY (SETTINGS granted)
    HomeScreen     home       = {};
    PairScreen     pair       = {};
    PortsOverlay   ports      = {};   // the ports' tabs over the pads, and DEVICES
    std::vector<NetDevice> example_devices;   // --screen devices without a host
    SettingsScreen settings_screen = {};
    PadLayouts     layouts    = {};
    PadEditor      editor     = {};
    RemoteStream   stream     = {};   // the stream's shape (placeholder until there's one)
    StreamView     stream_view = {};  // REMOTE PLAY's picture
    ShaderLibrary  shader_library = {};   // librashader, when it's there (REMOTE PLAY SHADER)
    std::string    presets_dir;           // the GPU path's presets: shaders/presets (Vulkan) or shaders/gl
    int32_t        shader_applied = -1;   // the preset index stream_view has (-1 = none asked yet)
    // A preset just applied that's too slow for this phone asks KEEP / REVERT
    // (frontends-common's shader_check, retroui's sheet). REVERT goes back to
    // the last preset that was fine (`shader_kept`: the one before the first
    // of a run of changes).
    ShaderCheck    shader_check = {};
    uint64_t       shader_check_asked_ms = 0;
    int32_t        shader_kept = 0;
    bool           shader_reverted = false;   // the next change is REVERT's: not checked again
    std::string    shader_path;           // its file
    NetClientStreamStats stream_last = {};   // the stream's counts a second ago
    double         stream_sampled = 0.0;     // when they were taken
    PadLink        stream_rates = {};        // the last second's fps, rate, losses
    AppSettings    settings   = {};
    TouchFingers   fingers    = {};   // every finger, for the pads
    TouchFocus     focus      = {};   // the gamepad's focus this frame (SETTINGS scrolls to it)
    RetroPad       touch_pad  = {};   // the touch pad's parts held this frame (pad_layout_draw)
    RetroPad       gamepad_pad = {};  // what the real gamepads hold, as a RetroPad (lights the pads' parts)
    bool           join_sent  = false;   // START was tapped for this connection (the pad joins a port)
    int32_t        start_frames = 0;     // frames START is still held for that tap
    Haptics        haptics    = {};   // VIBRATE ON PRESS
    RealGamepad    gamepad    = {};   // gamepads connected to the phone
    bool           touch_with_gamepad = false;   // REMOTE PLAY: touch controls shown although a gamepad is connected
    InputHold      back_hold = {};              // the pads: holding BACK goes to HOME
    Hosts          hosts;             // the paired hosts, discovery, pairing, the connection
    PairStatus     last_pair  = PairStatus::idle;   // hosts.pair last frame (a failure goes back to the list)
    PairStep       pair_step  = PairStep::list;     // PAIR A DEVICE's step
    bool           pair_internet = false;           // typing: ENTER A CODE (else a device on this network)
    bool           pair_entered = false;            // typing: the code went out (checking it)
    std::string    pair_name;                       // typing: the device picked ("" = THE OTHER DEVICE)
    int32_t        pair_host  = -1;                 // done: the new host (index in hosts.known)
    std::string    pair_beacon;                     // ENTER A CODE and GENERATE PAIRING CODE go through it
                                                    // ("" = the default; a link's)
    std::string    pair_granted;                    // done: what it lets this phone use, as shown
    std::string    settings_dir;      // settings/ ("" = nothing is saved)
    std::string    settings_path;     // settings/piccoletto.cfg ("" = nothing is saved)
    std::string    layouts_path;      // settings/layouts.cfg
    SettingsFile   settings_file;
    SettingsFile   layouts_file;
    bool           running    = false;
    bool           testing    = false;   // opened with --screen: the modes stay without a host
    bool           testing_watch = false;   // --screen remote_play-watching: REMOTE PLAY as a host without GAMEPAD gives it
    int32_t        pair_example = 0;     // --screen pair-typing / pair-code / pair-paired: 1 / 2 / 3
    uint64_t       guest_ready_at = 0;   // a guest's REMOTE PLAY: when what it may do was last shown
    uint32_t       guest_shown_what = 0xffffffffu;
    WebShell       web;               // the browser: the page has the controls (web_shell.h)
    uint32_t       web_pad_last = 0;  // the HTML pad's bits last frame (its QUICK button opens the menu once)
};

constexpr int32_t MAX_SHOWN_HOSTS = 32;   // HOME and SETTINGS list at most this many

// PAIR (Andrés, 2026-11-25; pair_screen.h): PAIR A DEVICE follows hosts.pair,
// GENERATE PAIRING CODE hosts.code. pair_view runs once a frame while PAIR is
// open (drawn here, or by the page in the browser: web_shell.h); pair_tap
// does what a tap (or the page) asked.
struct PairLists
{
    const char* names[HOSTS_MAX_FOUND] = {};
    const char* kinds[HOSTS_MAX_FOUND] = {};
    int32_t     count = 0;
};
