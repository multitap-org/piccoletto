// DEBUG's previews (app_debug.h).

#include "app_debug.h"
#include "app.h"

#include "app_ui_modes.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include "debug_screen.h"
#include "piccoletto_commit.h"
#include "piccoletto_version.h"

struct DebugPreview
{
    const char* name;    // --screen's
    const char* label;   // DEBUG's
};

static const DebugPreview PREVIEWS[] = {
    {"first-start", "FIRST START"},
    {"home", "HOME"},
    {"home-menu", "HOME: MENU"},
    {"home-reconnecting", "HOME: RECONNECTING"},
    {"pair", "PAIR"},
    {"pair-typing", "PAIR: TYPING A CODE"},
    {"pair-timed-out", "PAIR: PAIRING TIMED OUT"},
    {"pair-code", "PAIR: GENERATE A CODE"},
    {"pair-too-many", "PAIR: TOO MANY ATTEMPTS"},
    {"pair-paired", "PAIR: PAIRED WITH"},
    {"pair-not-known", "PAIR: PAIRED, NOT KNOWN YET"},
    {"pair-no-network", "PAIR: NETWORK ERROR"},
    {"gamepad", "GAMEPAD"},
    {"devices", "GAMEPAD: DEVICES"},
    {"gamepad-menu", "GAMEPAD: QUICK MENU"},
    {"gamepad-intro", "GAMEPAD: CONNECTING"},
    {"gamepad-connecting", "GAMEPAD: RECONNECTING (HOST SILENT, COUNTDOWN)"},
    {"remote_play", "REMOTE PLAY"},
    {"remote_play-watching", "REMOTE PLAY: WATCHING"},
    {"remote_play-removed", "REMOTE PLAY: A GUEST REMOVED BY THE HOST"},
    {"remote_play-menu", "REMOTE PLAY: QUICK MENU"},
    {"remote_play-intro", "REMOTE PLAY: CONNECTING"},
    {"remote_play-connecting", "REMOTE PLAY: RECONNECTING (HOST SILENT, COUNTDOWN)"},
    {"remote_play-headless", "REMOTE PLAY: HEADLESS MODE CARD"},
    {"remote_play-console", "REMOTE PLAY: A LINK CONSOLE (GBA 2, ▶ GBA 3 IN THE QUICK MENU)"},
    {"remote_play-stats", "REMOTE PLAY: STATISTICS (A SLOW HOST)"},
    {"remote_play-hud-good", "REMOTE PLAY: HUD (A GOOD CONNECTION)"},
    {"remote_play-hud-worse", "REMOTE PLAY: HUD (A WORSE CONNECTION)"},
    {"remote_play-hud-bad", "REMOTE PLAY: HUD (A BAD CONNECTION)"},
    {"settings", "SETTINGS"},
    {"settings-themes", "SETTINGS: THEME'S LIST"},
    {"files-unreadable", "SETTINGS COULD NOT BE READ"},
};
constexpr int32_t PREVIEW_COUNT = static_cast<int32_t>(sizeof(PREVIEWS) / sizeof(PREVIEWS[0]));

int32_t debug_preview_count()
{
    return PREVIEW_COUNT;
}

const char* debug_preview_label(int32_t index)
{
    return index >= 0 && index < PREVIEW_COUNT ? PREVIEWS[index].label : "";
}

// No preview: the example data and the no-host flag go.
void debug_preview_clear(App* app)
{
    app->testing = false;
    app->testing_watch = false;
    app->testing_removed = false;
    app->testing_stats = false;
    app->testing_hud = HudPreview::none;
    app->testing_headless_card = false;
    app->testing_reconnecting = false;
    app->testing_silent_since = 0;
    app->testing_intro = false;
    app->screens.headless_card_since = 0;
    if (app->hosts.link.status != LinkStatus::ready)
    {
        app->hosts.stream.console_known = false;   // (the console preview's example)
        app->hosts.stream.console_offer = NetStreamConsole{0, "", ""};
    }
    app->pair.example = 0;
    app->screens.settings.theme_list_open = false;
    app->screens.settings.beacon_shown = -1;
}

// Sets `app` up for the preview `name` (--screen's names) and says which
// screen shows it and what opens over it. False for no such name.
bool debug_preview_setup(App* app, const char* name, Screen* screen, PreviewOverlay* overlay)
{
    static const char* const PAIR_EXAMPLES[] = {"pair-typing", "pair-code", "pair-paired", "pair-timed-out", "pair-too-many",
                                                "pair-not-known", "pair-no-network"};
    static const char* const SCREEN_NAMES[] = {"home", "pair", "gamepad", "remote_play", "settings", "rooms"};
    static const Screen SCREENS[] = {Screen::home, Screen::pair, Screen::gamepad, Screen::remote_play, Screen::settings, Screen::rooms};
    *overlay = PreviewOverlay::none;
    for (int32_t i = 0; i < 6; i++)
    {
        if (std::strcmp(name, SCREEN_NAMES[i]) == 0)
        {
            *screen = SCREENS[i];
            app->testing = true;
            return true;
        }
    }
    constexpr int32_t PAIR_EXAMPLE_COUNT = static_cast<int32_t>(sizeof(PAIR_EXAMPLES) / sizeof(PAIR_EXAMPLES[0]));
    for (int32_t e = 0; e < PAIR_EXAMPLE_COUNT; e++)
    {
        if (std::strcmp(name, PAIR_EXAMPLES[e]) == 0)
        {
            app->pair.example = e + 1;   // pair_example: 1 typing, 2 code, 3 paired, 4 timed out, 5 too many, 6 not known, 7 no network
            app->testing = true;
            *screen = Screen::pair;
            return true;
        }
    }
    if (std::strcmp(name, "remote_play-watching") == 0)
    {
        // REMOTE PLAY as a host that gave no GAMEPAD shows it (no host needed).
        app->testing = true;
        app->testing_watch = true;
        *screen = Screen::remote_play;
        return true;
    }
    if (std::strcmp(name, "remote_play-removed") == 0)
    {
        // A guest the host KICKed: REMOVED and why, OK goes home (no host needed).
        app->testing = true;
        app->testing_removed = true;
        *screen = Screen::remote_play;
        return true;
    }
    if (std::strcmp(name, "remote_play-stats") == 0)
    {
        // STATISTICS with example numbers: a host whose game runs at 33 (no host needed).
        app->testing = true;
        app->testing_stats = true;
        *screen = Screen::remote_play;
        return true;
    }
    static const char* const HUD_NAMES[] = {"remote_play-hud-good", "remote_play-hud-worse", "remote_play-hud-bad"};
    static const HudPreview HUD_PREVIEWS[] = {HudPreview::good, HudPreview::worse, HudPreview::bad};
    for (int32_t i = 0; i < 3; i++)
    {
        if (std::strcmp(name, HUD_NAMES[i]) == 0)
        {
            // The HUD card shown over REMOTE PLAY with one level's numbers (no host needed).
            app->testing = true;
            app->testing_hud = HUD_PREVIEWS[i];
            *screen = Screen::remote_play;
            return true;
        }
    }
    if (std::strcmp(name, "remote_play-headless") == 0)
    {
        // HEADLESS MODE's card, as the owner sees it when the stream starts (no host needed).
        app->testing = true;
        app->testing_headless_card = true;
        *screen = Screen::remote_play;
        return true;
    }
    if (std::strcmp(name, "remote_play-console") == 0)
    {
        // Streaming a link cable's console: its name after the host's (no host needed).
        app->testing = true;
        app->hosts.stream.console_known = true;
        app->hosts.stream.console.number = 2;
        app->hosts.stream.console.short_name = "GBA 2";
        app->hosts.stream.console.full_name = "GAME BOY ADVANCE 2";
        app->hosts.stream.console_offer = NetStreamConsole{3, "GBA 3", "GAME BOY ADVANCE 3"};   // the quick menu's ▶ GBA 3
        *screen = Screen::remote_play;
        return true;
    }
    if (std::strcmp(name, "devices") == 0)
    {
        // DEVICES over GAMEPAD, with an example list (no host needed).
        app->testing = true;
        *overlay = PreviewOverlay::devices;
        *screen = Screen::gamepad;
        return true;
    }
    if (std::strcmp(name, "gamepad-menu") == 0 || std::strcmp(name, "remote_play-menu") == 0)
    {
        // The quick menu over the pads (no host needed).
        app->testing = true;
        *overlay = PreviewOverlay::quick_menu;
        *screen = std::strcmp(name, "gamepad-menu") == 0 ? Screen::gamepad : Screen::remote_play;
        return true;
    }
    if (std::strcmp(name, "gamepad-intro") == 0 || std::strcmp(name, "remote_play-intro") == 0)
    {
        // CONNECTING, over and over (no host needed; app_stream.cpp starts it again).
        app->testing = true;
        app->testing_intro = true;
        *screen = std::strcmp(name, "gamepad-intro") == 0 ? Screen::gamepad : Screen::remote_play;
        return true;
    }
    if (std::strcmp(name, "gamepad-connecting") == 0 || std::strcmp(name, "remote_play-connecting") == 0)
    {
        // The host silent: RECONNECTING with its countdown, over and
        // over (no host needed; app_stream.cpp fakes the silence).
        app->testing = true;
        uint64_t now_ms = SDL_GetTicks();
        app->testing_silent_since = now_ms > 0 ? now_ms : 1;
        *screen = std::strcmp(name, "gamepad-connecting") == 0 ? Screen::gamepad : Screen::remote_play;
        return true;
    }
    if (std::strcmp(name, "home-reconnecting") == 0)
    {
        // Every paired host that isn't ONLINE says RECONNECTING… (pair one
        // first to see it).
        app->testing_reconnecting = true;
        *screen = Screen::home;
        return true;
    }
    if (std::strcmp(name, "home-menu") == 0)
    {
        app->screens.home.menu_open = true;
        *screen = Screen::home;
        return true;
    }
    if (std::strcmp(name, "settings-themes") == 0)
    {
        app->screens.settings.theme_list_open = true;
        *screen = Screen::settings;
        return true;
    }
    if (std::strcmp(name, "first-start") == 0)
    {
        // FIRST START with its real defaults (the default name); what is
        // picked there is given back when it is left (enter_first_start).
        app->screens.first_start_preview = true;
        *screen = Screen::first_start;
        return true;
    }
    if (std::strcmp(name, "debug") == 0)
    {
        *screen = Screen::debug;   // the list itself (--screen debug)
        return true;
    }
    if (std::strcmp(name, "files-unreadable") == 0)
    {
        app->files.error_open = true;   // the card over HOME (nothing is changed on disk)
        std::snprintf(app->files.error_files, sizeof(app->files.error_files), "%s", "PICCOLETTO.CFG, HOSTS.CFG");
        app->files.error_identity = true;   // (and the key's line)
        *screen = Screen::home;
        return true;
    }
    return false;
}

// A tap on DEBUG's list: that preview, now.
void debug_preview_open(App* app, int32_t index)
{
    if (index < 0 || index >= PREVIEW_COUNT)
    {
        return;
    }
    debug_preview_clear(app);
    Screen screen = Screen::home;
    PreviewOverlay overlay = PreviewOverlay::none;
    if (!debug_preview_setup(app, PREVIEWS[index].name, &screen, &overlay))
    {
        return;
    }
    SDL_Log("DEBUG: %s", PREVIEWS[index].label);
    go_to(app, screen);
    debug_preview_open_overlay(app, overlay);
}

// After going to the preview's screen (which closes what was over the last one).
void debug_preview_open_overlay(App* app, PreviewOverlay overlay)
{
    app->overlays.devices_open = overlay == PreviewOverlay::devices;
    if (overlay == PreviewOverlay::quick_menu)
    {
        open_menu(app);
    }
}

NavRequest draw_debug(App* app, int32_t* picked)
{
    const char* labels[PREVIEW_COUNT];
    for (int32_t i = 0; i < PREVIEW_COUNT; i++)
    {
        labels[i] = PREVIEWS[i].label;
    }
    // Which build this is; the commit is "" when it was built without git.
    const char* build = PICCOLETTO_COMMIT[0] != '\0' ? "piccoletto " PICCOLETTO_VERSION ", commit " PICCOLETTO_COMMIT
                                                     : "piccoletto " PICCOLETTO_VERSION;
    return debug_screen_draw(&app->screens.debug, &app->ui, &app->strings, build, labels, PREVIEW_COUNT, picked);
}

void debug_stream_stats(PadLink* link)
{
    // Andrés's VM host of 2026-12-17: the game at 33 there, all of it arriving.
    link->state = LinkShown::ready;
    link->ping_ms = 142;
    link->streaming = true;
    link->fps = 33;
    link->kbps = 3800;
    link->decode_us = 410;
    link->host_known = true;
    link->host_game_fps_100 = 3312;
    link->host_coded_fps_100 = 3310;
    link->host_code_us = 870;
    link->host_skipped = 0;
    link->host_sent_fps_100 = 3305;
    link->host_pending = 2048;
    // 190 ms, uneven, with a hiccup in the middle.
    link->latency_ms = 190.0f;
    for (uint32_t i = 0; i < STATS_HUD_COLUMNS; i++)
    {
        link->latency_columns[i] = i >= 34 && i < 38 ? 300.0f : 184.0f + static_cast<float>(i * 7 % 13);
    }
}

void debug_hud_link(HudPreview preview, PadLink* link)
{
    // The mockup's three: 20 ms, 65 ms with a little loss, 140 ms losing frames.
    link->state = LinkShown::ready;
    link->streaming = true;
    link->host_known = true;
    link->ping_ms = 20;
    link->loss = 0.0f;
    link->fps = 60;
    link->host_sent_fps_100 = 6000;
    link->kbps = 2400;
    link->lost = 0;
    link->audio_gaps = 0;
    if (preview == HudPreview::worse)
    {
        link->ping_ms = 65;
        link->loss = 0.004f;
        link->kbps = 2100;
    }
    else if (preview == HudPreview::bad)
    {
        link->ping_ms = 140;
        link->loss = 0.032f;
        link->fps = 52;
        link->kbps = 1100;
        link->lost = 12;
        link->audio_gaps = 3;
    }
}
