#pragma once

// What differs by platform: the one list. Everything else in src/ asks one of
// these questions (named for what is asked, not for which platform answers)
// and has no platform #if of its own. Only this folder spells the platform,
// in SDL's names (SDL_PLATFORM_*), so a rule that depends on the platform is
// found here. (Same as piccolo's src/platform/platform.h.)
//
// Light on purpose (no GUI, no retroui, no SDL beyond its platform macros):
// the net module and its test include it.

#include <cstddef>
#include <cstdint>

#include <SDL3/SDL_platform_defines.h>

struct SDL_Window;

// --- Facts: constants, true or false on the platform that builds ------------

// The browser build (web/): the page owns the window, the core is not there
// and the network is WebRTC through the beacon only. Used by the functions
// below to tell the browser's page from the others.
#if defined(SDL_PLATFORM_EMSCRIPTEN)
constexpr bool PICCOLETTO_BROWSER = true;
#else
constexpr bool PICCOLETTO_BROWSER = false;
#endif

// A phone or tablet (Android; iOS has no build yet and counts as not
// mobile). Used by the facts below that follow the phone.
#if defined(SDL_PLATFORM_ANDROID)
constexpr bool PICCOLETTO_MOBILE = true;
#else
constexpr bool PICCOLETTO_MOBILE = false;
#endif

// Where piccoletto's folder was before it followed piccolo's rules: under
// $XDG_DATA_HOME / $HOME first (old_root in app_files.cpp, which moves the
// settings once). Not on Android: apps may have a HOME that isn't theirs, so
// only SDL's folder was used there.
constexpr bool PICCOLETTO_FOLDER_UNDER_HOME = !PICCOLETTO_MOBILE;

// Full screen on a phone, always: SDL's activity hides the status and
// navigation bars (immersive) only for a fullscreen window (main.cpp).
constexpr bool PICCOLETTO_FULL_SCREEN_ALWAYS = PICCOLETTO_MOBILE;

// The LAN (discovery, ENet) exists. A browser has only WebRTC: there every
// host is met through its beacon (hosts_create in hosts.cpp).
constexpr bool PICCOLETTO_HAS_LAN = !PICCOLETTO_BROWSER;

// --- Functions: what a fact cannot say --------------------------------------

// Turns the screen. On the desktop it swaps the window's width and height.
// On a phone the screen follows the phone by itself (unless the system's
// rotation lock is on: SDL asks Android for "full user"); ROTATE locks it to
// the other side, whatever the sensor and the system lock say, until the next
// ROTATE. In the browser the page locks the screen's orientation (phones, and
// only in full screen; elsewhere the browser says no and nothing turns).
void platform_rotate_window(SDL_Window* window);

// Back on HOME with nothing open: the app goes to the background (it keeps
// running). Android: the activity's moveTaskToBack (PiccolettoActivity.toBackground);
// the desktop: the window is minimized; the browser: nothing (the page stays).
void platform_to_background(SDL_Window* window);

// SEND CODE: `text` to whoever sits at the piccolo. Android: its share sheet
// (PiccolettoActivity.shareText); elsewhere the clipboard.
void platform_share_text(const char* text);

// The browser: the page has the controls (web_shell.h), unless it was opened
// with ?ui=app (piccoletto's own screens in the canvas). False elsewhere.
bool platform_page_has_controls();

// The browser: the page's link after '#' (location.hash) copied into `out`
// (cut at `capacity` - 1 bytes), true when the page gave one (it may be
// empty). Elsewhere false, and `out` is "".
bool platform_start_link(char* out, size_t capacity);

// The browser: takes the '#' and what follows off the page's address (so a
// reload or a bookmark doesn't keep a link's token). Elsewhere nothing.
void platform_clear_start_link();

// The browser: its name from the user agent (EDGE, OPERA, SAMSUNG INTERNET,
// FIREFOX, CHROME, SAFARI), for a device name never set ("FIREFOX
// (piccoletto)" as the desktop's "<HOST NAME> (piccoletto)"). False, and
// `out` "", elsewhere or when the browser isn't one of those.
bool platform_browser_name(char* out, size_t capacity);

// A real keyboard is connected (the button guide's line shows on a phone only
// with one, or a gamepad). Android: one with letters, not the system's own
// on-screen one nor a gamepad's keys (PiccolettoActivity.hasKeyboard, asked
// through JNI: call it now and then, not every frame). The desktop and the
// browser: true.
bool platform_has_keyboard();
