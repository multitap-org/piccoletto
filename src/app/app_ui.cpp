// One frame of piccoletto's own screens: the screen that is up and what is
// drawn over it (the pause strip, the guest's and watcher's cards, DEVICES,
// the quick menu, KEEP / REVERT).

#include "app_ui.h"
#include "app.h"

#include "app_debug.h"

#include "app_hosts.h"
#include "app_ui_modes.h"
#include "app_pair.h"
#include "app_shaders.h"
#include "app_stream.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include <SDL3/SDL.h>

#include "first_start_screen.h"
#include "gamepad_screen.h"
#include "guide_bar.h"
#include "home_screen.h"
#include "hud_view.h"
#include "stats_hud.h"
#include "input_hold.h"
#include "key_text.h"
#include "hosts.h"
#include "imgui.h"
#include "piccoletto_text.h"
#include "piccoletto_version.h"
#include "platform.h"
#include "ports_widget.h"
#include "quick_menu.h"
#include "real_gamepad.h"
#include "remote_play_screen.h"
#include "retropad.h"
#include "settings_screen.h"
#include "shader_check_view.h"
#include "shader_presets.h"
#include "side_panel.h"   // SIDE_PANEL_GUIDE: the guide line's height
#include "touch_ui.h"

// --- Over the pads ----------------------------------------------------------

// A line at the bottom of HOME and PAIR while the paired list
// (net_devices.cfg) is there but could not be read: a pairing made now says
// PAIRED WITH and isn't kept (n14; the library logs it, nobody said it).
static void draw_trust_strip(App* app)
{
    if (!app->hosts.trust_unreadable || (app->screen != Screen::home && app->screen != Screen::pair))
    {
        return;
    }
    const char* text = piccoletto_text(&app->strings, Str::trust_unreadable);
    float text_width = touch_ui_text_width(&app->ui, text, TouchText::normal);
    float text_height = touch_ui_text_height(&app->ui, TouchText::normal);
    float x = (touch_ui_width(&app->ui) - text_width) / 2.0f;
    float y = touch_ui_height(&app->ui) - text_height - 6.0f;
    touch_ui_rect(&app->ui, x - 4.0f, y - 2.0f, text_width + 8.0f, text_height + 4.0f, 0xB0000000u);
    touch_ui_text(&app->ui, x, y, text, app->ui.palette.text_highlight, TouchText::normal);
}

// The quick menu: SHADER / PACING picked in it are saved when it closes.
// The host's game is paused (GAMEPAD / REMOTE PLAY): a strip at the top
// says so and why, since the phone's START only reaches the game, never
// the host's menus (Andrés, 2026-11-21). USER alone: RESUME in the quick
// menu lifts it; the others only the host lifts. Drawn in the screen, not
// a window: the pads under it keep their taps.
static void draw_pause_banner(App* app)
{
    uint32_t causes = 0;
    if (!hosts_pause(&app->hosts, &causes) || causes == 0)
    {
        return;
    }
    const Localization* strings = &app->strings;
    const char* why = "";
    if ((causes & NET_PAUSE_MENU) != 0)
    {
        why = piccoletto_text(strings, Str::pause_menu);
    }
    else if ((causes & NET_PAUSE_FOCUS) != 0)
    {
        why = piccoletto_text(strings, Str::pause_focus);
    }
    else if ((causes & NET_PAUSE_CONTROLLERS) != 0)
    {
        why = piccoletto_text(strings, Str::pause_controllers);
    }
    else if ((causes & NET_PAUSE_BACKGROUND) != 0)
    {
        why = piccoletto_text(strings, Str::pause_background);
    }
    float width = touch_ui_width(&app->ui);
    char text[128];
    if (why[0] != '\0')
    {
        std::snprintf(text, sizeof(text), piccoletto_text(strings, Str::pause_on_why), selected_host(app), why);
    }
    else
    {
        std::snprintf(text, sizeof(text), piccoletto_text(strings, Str::pause_on), selected_host(app));
    }
    // A long host name: the cause matters more than the name.
    constexpr float MARGIN = 30.0f;   // clear of the quick menu's arrow at the top right
    if (touch_ui_text_width(&app->ui, text, TouchText::normal) > width - 2.0f * MARGIN)
    {
        if (why[0] != '\0')
        {
            std::snprintf(text, sizeof(text), piccoletto_text(strings, Str::pause_why), why);
        }
        else
        {
            std::snprintf(text, sizeof(text), "%s", piccoletto_text(strings, Str::pause_paused));
        }
    }
    float text_width = touch_ui_text_width(&app->ui, text, TouchText::normal);
    float text_height = touch_ui_text_height(&app->ui, TouchText::normal);
    float x = (width - text_width) / 2.0f;
    float y = 6.0f;
    touch_ui_rect(&app->ui, x - 4.0f, y - 2.0f, text_width + 8.0f, text_height + 4.0f, 0xB0000000u);
    touch_ui_text(&app->ui, x, y, text, app->ui.palette.text, TouchText::normal);
}

// REMOTE PLAY's card. A guest: JOINING while it connects; then what it may
// do (for a few seconds); a failure stays until OK (back to HOME). A paired
// host that gave no GAMEPAD: WATCHING and why, for a few seconds once
// connected.
struct WatchCard
{
    bool        shown = false;
    const char* title = "";   // translated
    const char* line = "";    // translated
    char        own_line[192] = {};   // in its place, not "": with a name or keys (key_text.h) in it
    bool        failed = false;   // with an OK button
    bool        asking = false;   // the host's user hasn't answered yet: with a CANCEL button
    const char* ok_id = "##guest_ok";
};

// What the card says this frame (and the clock of its few seconds).
static WatchCard watch_card_state(App* app)
{
    const Localization* strings = &app->strings;
    WatchCard card;
    if (app->testing_removed)
    {
        // DEBUG's preview of a kicked guest's card.
        card.failed = true;
        card.title = piccoletto_text(strings, Str::card_removed);
        card.line = piccoletto_text(strings, Str::net_refused_guest_kicked);
        card.shown = true;
        return card;
    }
    card.failed = guest_mode(app) && app->hosts.link.status == LinkStatus::failed;
    if (!guest_mode(app))
    {
        if (!watch_only(app) || (app->hosts.link.status != LinkStatus::ready && !app->testing))
        {
            app->screens.guest_ready_at = 0;
            return card;
        }
        if (app->screens.guest_ready_at == 0)
        {
            app->screens.guest_ready_at = SDL_GetTicks();
        }
        if (SDL_GetTicks() - app->screens.guest_ready_at > 4000)
        {
            return card;
        }
        card.title = piccoletto_text(strings, Str::card_watching);
        card.line = piccoletto_text(strings, Str::card_no_gamepad);
    }
    else if (card.failed)
    {
        // KICK (or BAN) at the host: REMOVED and why, as the other ends.
        Str title = app->hosts.guest.ended ? Str::card_stream_ended
                    : app->hosts.link.refusal == NetClientRefusal::guest_full   ? Str::card_session_full
                    : app->hosts.link.refusal == NetClientRefusal::guest_kicked ? Str::card_removed
                                                                                : Str::card_couldnt_join;
        card.title = piccoletto_text(strings, title);
        card.line = piccoletto_text(strings, hosts_failure_text(&app->hosts));
    }
    else if (app->hosts.link.status != LinkStatus::ready)
    {
        card.title = piccoletto_text(strings, Str::card_joining);
        card.line = piccoletto_text(strings, Str::card_connecting);
        app->screens.guest_ready_at = 0;
        uint32_t left = 0;
        card.asking = hosts_guest_asking(&app->hosts, static_cast<double>(SDL_GetTicks()) / 1000.0, &left);
        if (card.asking)
        {
            const char* host = app->hosts.guest.is_public ? selected_host(app) : piccoletto_text(strings, Str::join_the_host);
            std::snprintf(card.own_line, sizeof(card.own_line), piccoletto_text(strings, Str::join_waiting), host,
                          static_cast<unsigned>(left));
        }
    }
    else
    {
        if (app->screens.guest_ready_at == 0)
        {
            app->screens.guest_ready_at = SDL_GetTicks();
        }
        bool play = app->hosts.guest.level == NetGuestLevel::play;
        bool port = app->hosts.guest.port != NET_GUEST_NO_PORT;
        // Shown 4 s after joining, and again whenever it changes. No port yet
        // is no more than START not pressed: it said NO FREE PORT with every
        // port free (Andrés, 2026-12-25).
        uint32_t what = play ? (port ? 2u : 1u) : 0u;
        if (what != app->screens.guest_shown_what)
        {
            app->screens.guest_shown_what = what;
            app->screens.guest_ready_at = SDL_GetTicks();
        }
        if (SDL_GetTicks() - app->screens.guest_ready_at > 4000)
        {
            return card;
        }
        card.title = piccoletto_text(strings, play && port ? Str::card_playing : Str::card_watching);
        card.line = piccoletto_text(strings, !play ? Str::card_watch_only : Str::card_pad_plays);
        if (play && !port)
        {
            char start[16] = {};
            char enter[16] = {};
            key_text_mark(start, sizeof(start), "START");
            key_text_mark(enter, sizeof(enter), "ENTER");
            std::snprintf(card.own_line, sizeof(card.own_line), piccoletto_text(strings, Str::card_press_start), start, enter);
        }
    }
    card.shown = true;
    return card;
}

// --- HEADLESS MODE's card --------------------------------------------------------

constexpr uint64_t HEADLESS_CARD_MS = 8000;

bool headless_card_shown(App* app, uint64_t now_ms)
{
    AppScreens* screens = &app->screens;
    if (app->testing_headless_card)
    {
        screens->headless_card_since = screens->headless_card_since != 0 ? screens->headless_card_since : now_ms;
        return app->screen == Screen::remote_play;   // (the preview stays)
    }
    if (!hosts_streaming(&app->hosts))
    {
        screens->headless_card_done = false;   // the next stream shows it again
        screens->headless_card_since = 0;
        return false;
    }
    bool offered = app->screen == Screen::remote_play && hosts_headless_offered(&app->hosts) && !app->hosts.stream.headless_on &&
                   hosts_game_running(&app->hosts) == 1;
    if (offered && !screens->headless_card_done)
    {
        screens->headless_card_done = true;
        screens->headless_card_since = now_ms;
    }
    if (!offered || screens->headless_card_since == 0 || now_ms - screens->headless_card_since >= HEADLESS_CARD_MS)
    {
        screens->headless_card_since = 0;
        return false;
    }
    return true;
}

// retroui's HUD card, as piccolo's: "[HEADLESS] ONLY YOU SEE THE GAME" /
// "[START]o HEADLESS MODE", the ring filling while START is held.
// At the bottom right, as piccolo's cards, over the squares when they are
// there. With the pad on the screen, which has its buttons there: at the
// picture's bottom upright, the top sideways, and under the squares over a
// tall picture (the DS).
static void draw_headless_card(App* app, bool pad_shown, uint64_t now_ms)
{
    if (!headless_card_shown(app, now_ms))
    {
        return;
    }
    const Localization* strings = &app->strings;
    HudCard card;
    std::snprintf(card.chip, sizeof(card.chip), "%s", piccoletto_text(strings, Str::status_headless));
    std::snprintf(card.title, sizeof(card.title), "%s", piccoletto_text(strings, Str::card_headless_offer));
    // (With no gamepad, a desktop's START is Enter.)
    bool enter = !PICCOLETTO_MOBILE && !app->web.active && !real_gamepad_connected(&app->input.gamepad);
    std::snprintf(card.key, sizeof(card.key), "%s", enter ? "ENTER" : "START");
    std::snprintf(card.after, sizeof(card.after), "%s", piccoletto_text(strings, Str::quick_go_headless));
    card.hold = true;
    const InputHold* hold = &app->input.headless_hold.hold;
    if (hold->since_ms != 0 && !hold->fired && now_ms > hold->since_ms)
    {
        float held = static_cast<float>(now_ms - hold->since_ms) / static_cast<float>(INPUT_LONG_PRESS_MS);
        card.key_fill = held < 1.0f ? held : 1.0f;
    }
    card.since_ms = app->screens.headless_card_since;
    if (!app->testing_headless_card && now_ms - card.since_ms > HEADLESS_CARD_MS - 500)
    {
        card.alpha = static_cast<float>(HEADLESS_CARD_MS - (now_ms - card.since_ms)) / 500.0f;   // fading out
    }
    HudStack stack;
    hud_view_clear(&stack);
    hud_view_add_card(&stack, &card);
    const ImGuiViewport* screen = ImGui::GetMainViewport();
    float scale = static_cast<float>(app->ui.scale > 0 ? app->ui.scale : 1);
    HudArea area;
    area.right = screen->Size.x / scale;
    area.top = 0.0f;
    area.bottom = screen->Size.y / scale - HUD_VIEW_MARGIN;
    float card_height = hud_view_card_height(&card, hud_view_card_width(&area));
    const StatsHudRect* squares = &app->screens.hud.squares;   // (empty in the browser: the page has its own)
    bool sideways = screen->Size.x > screen->Size.y;
    if (pad_shown && sideways)
    {
        area.bottom = HUD_VIEW_MARGIN + card_height;
    }
    else if (pad_shown && squares->y <= STATS_HUD_SQUARE_MARGIN)
    {
        area.bottom = squares->y + squares->height + HUD_VIEW_GAP + card_height;
    }
    else if (pad_shown || (sideways && squares->height > 0.0f))
    {
        area.bottom = squares->y - STATS_HUD_SQUARE_MARGIN - HUD_VIEW_GAP;
    }
    // (EDIT LAYOUT can leave them near the top.)
    area.bottom = std::fmax(area.bottom, HUD_VIEW_MARGIN + card_height);
    hud_view_draw(&stack, &area, app->ui.font, app->ui.scale, now_ms, true);
}

// Draws it as retroui's touch card; true when its button was tapped.
static bool draw_watch_card(App* app, const WatchCard* card)
{
    TouchCard touch;
    touch.title = card->title;
    touch.text = card->own_line[0] != '\0' ? card->own_line : card->line;
    if (card->failed || card->asking)
    {
        touch.button = piccoletto_text(&app->strings, card->failed ? Str::common_ok : Str::common_cancel);
    }
    return touch_card(&app->ui, card->ok_id, &touch);
}

// --- DEVICES ----------------------------------------------------------------

// Who plays on the host's ports: its list (`known` once it came), or for
// testing without a host (--screen devices) an example list.
static std::vector<NetDevice>* ports_list(App* app, bool* known)
{
    std::vector<NetDevice>* example = &app->screens.example_devices;
    if (!(app->testing && app->hosts.link.status != LinkStatus::ready))
    {
        *known = app->hosts.ports.devices_known;
        return &app->hosts.ports.devices;
    }
    if (example->empty())
    {
        // (The last one on no port: DISABLED.)
        static const char* const NAMES[] = {"8BITDO SN30 1", "MY PHONE 1", "ANA'S PHONE 1", "KEYBOARD 1", "8BITDO SN30 2"};
        static const uint8_t PORTS[] = {1, 2, 4, 1, 0};
        for (uint32_t i = 0; i < 5; i++)
        {
            NetDevice device;
            device.controller = i;
            device.kind = i == 3 ? NetDeviceKind::keyboard : (i == 0 || i == 4 ? NetDeviceKind::gamepad : NetDeviceKind::network);
            device.ports = PORTS[i];
            device.owner = i == 1 ? NetDeviceOwner::yours : (i == 2 ? NetDeviceOwner::other : NetDeviceOwner::host);
            device.name = NAMES[i];
            example->push_back(device);
        }
    }
    *known = true;
    return example;
}

// DEVICES opened or closed since the last frame (DONE, back, the quick
// menu, leaving the mode: wherever it was closed): opened, nothing staged;
// closed, the staged moves go to the host (as piccolo's: they happen then).
static void follow_devices(App* app)
{
    PortsWidget* widget = &app->screens.ports;
    bool on_pads = app->screen == Screen::gamepad || app->screen == Screen::remote_play;
    bool open = app->overlays.devices_open && on_pads;
    if (open && !widget->open)
    {
        // A real gamepad connected: port 1's first gamepad picked (as
        // piccolo's); touch only: nothing (a finger picks).
        bool known = false;
        ports_widget_open(widget, ports_list(app, &known), real_gamepad_connected(&app->input.gamepad));
    }
    if (open || !widget->open)
    {
        return;
    }
    std::vector<PortsStagedMove> moves;
    ports_widget_close(widget, &moves);
    bool known = false;
    std::vector<NetDevice>* list = ports_list(app, &known);
    bool example = list == &app->screens.example_devices;
    for (size_t m = 0; m < moves.size(); m++)
    {
        for (size_t i = 0; i < list->size(); i++)
        {
            NetDevice* device = &(*list)[i];
            if (device->controller != moves[m].controller || device->device != moves[m].device)
            {
                continue;
            }
            if (example)
            {
                // The example list: moved here (-1 = on no port).
                device->ports = static_cast<uint8_t>(moves[m].port < 0 ? 0u : 1u << moves[m].port);
            }
            else
            {
                hosts_move_device(&app->hosts, device, moves[m].port);
            }
        }
    }
}

// --- The frame --------------------------------------------------------------

// The canvas: REMOTE PLAY's picture, as big as its shape allows; nothing
// else (the page draws the rest, and hides the canvas outside the modes).
static void draw_web_screen(App* app)
{
    app->ui.fingers = &app->input.fingers;   // (the canvas's: the game's touch)
    touch_ui_begin_screen(&app->ui, "##screen");
    if (app->screen == Screen::remote_play)
    {
        if (!app->web.pad_shown)
        {
            // Black around the picture. With the page's touch pad it is the
            // theme's background (the window's), as the pad's (Andrés, 2026-12-18).
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(0.0f, 0.0f), ImGui::GetIO().DisplaySize, IM_COL32_BLACK);
        }
        remote_play_screen_draw_picture(&app->ui, &app->stream.shape);
        if (app->stream.view.drawn)
        {
            held_connecting_draw(&app->stream.held, &app->ui, &app->strings, &app->stream.view, nullptr);
        }
    }
    touch_ui_end_screen();
}

// --- FIRST START's button guide ---------------------------------------------

// piccolo's button guide line (retroui's guide_bar, the same widget), by
// piccolo's rule: always on the desktop; on a phone only with a gamepad or a
// real keyboard connected, never for touch. The keys are the controller's:
// the keyboard's TAB NEXT, ENTER START; a gamepad's pick button and START.
// A phone's line takes the bottom strip. Returns the height it takes
// (retro pixels; 0: none); `draw` false only measures.
static float first_start_guide(App* app, bool draw)
{
    bool gamepad = real_gamepad_connected(&app->input.gamepad);
    bool keyboard = !PICCOLETTO_MOBILE || app->screens.keyboard_there;
    if (!gamepad && !keyboard)
    {
        return 0.0f;
    }
    if (!draw)
    {
        return SIDE_PANEL_GUIDE;
    }
    // The one used last, when both are there.
    bool pad_keys = gamepad && (!keyboard || app->screens.guide_gamepad);
    char accept[8] = {};
    real_gamepad_accept_label(&app->input.gamepad, accept, sizeof(accept));
    GuideBar bar;
    bar.shown = true;
    bar.strip = PICCOLETTO_MOBILE;
    bar.count = 2;
    bar.items[0].key_count = 1;
    bar.items[0].keys[0] = pad_keys ? accept : "TAB";
    bar.items[0].faces[0] = pad_keys ? RetroUiFace::b : RetroUiFace::none;   // (the bottom button: RetroPad's B place)
    bar.items[0].word = piccoletto_text(&app->strings, pad_keys ? Str::guide_pick : Str::guide_next);
    bar.items[1].key_count = 1;
    bar.items[1].keys[0] = pad_keys ? "START" : "ENTER";
    bar.items[1].word = piccoletto_text(&app->strings, Str::first_start_start);
    float width = touch_ui_width(&app->ui);
    guide_bar_draw(&bar, app->ui.font, app->ui.scale, 0.0f, width, touch_ui_height(&app->ui), false);
    return SIDE_PANEL_GUIDE;
}

// --- REMOTE PLAY -----------------------------------------------------------

// REMOTE PLAY with its HUD: the card's words from this frame's link, its
// level and corner from the settings.
static NavRequest draw_remote_play(App* app, const PadLink* link, bool show_touch)
{
    RemoteHud* hud = &app->screens.hud;
    HudRole role = HudRole::player;
    if (watch_only(app))
    {
        role = HudRole::watching;
    }
    else if (guest_mode(app))
    {
        role = HudRole::guest;
    }
    hud->pad_square = !watch_only(app);
    PadLink shown = *link;
    if (app->testing_hud != HudPreview::none)
    {
        debug_hud_link(app->testing_hud, &shown);   // MENU > DEBUG > REMOTE PLAY: HUD ...: example numbers
    }
    int32_t port = app->testing_hud != HudPreview::none ? 1 : hosts_pad_port(&app->hosts);
    // The console we stream when it's a link cable's (PORT 1 · GBA 2).
    const NetStreamConsole* console = &app->hosts.stream.console;
    const char* console_name = app->hosts.stream.console_known ? console->short_name.c_str() : nullptr;
    bool upright = touch_ui_height(&app->ui) > touch_ui_width(&app->ui);
    uint32_t position = app->settings.statistics_position;
    hud->custom = position == STATISTICS_POSITION_CUSTOM;
    hud->corner = hud->custom ? StatsHudCorner::top_left : static_cast<StatsHudCorner>(position);
    hud->spot.x = static_cast<float>(app->settings.statistics_x[upright ? 1 : 0]) / 1000.0f;
    hud->spot.y = static_cast<float>(app->settings.statistics_y[upright ? 1 : 0]) / 1000.0f;
    // The previews show their level; the VHS look's words have the corners to themselves.
    hud->statistics = app->settings.statistics;
    if (app->testing_hud != HudPreview::none)
    {
        hud->statistics = STATISTICS_DETAILED;
    }
    else if (app->testing_stats)
    {
        hud->statistics = STATISTICS_TIMING;
    }
    if (held_connecting_shown(&app->stream.held))
    {
        hud->statistics = STATISTICS_OFF;
    }
    double game_fps = app->stream.view.has_picture ? app->stream.view.info.fps : 0.0;
    remote_hud_fill(&hud->card, hud->statistics, &app->strings, &shown, port, role, console_name, game_fps,
                    app_renderer_name(app));
    NavRequest action = remote_play_screen_draw(&app->ui, &app->strings, show_touch, &app->stream.shape,
                                                &app->screens.touch_pad.layouts, &app->screens.touch_pad.editor,
                                                &app->screens.touch_pad.squares, hud);
    if (hud->next_level && app->testing_hud == HudPreview::none && !app->testing_stats)
    {
        piccoletto_settings_set_statistics(&app->settings, remote_hud_next_level(app->settings.statistics));
        save_settings(app);
    }
    if (hud->dropped)
    {
        piccoletto_settings_set_statistics_spot(&app->settings, upright, hud->drag.spot.x, hud->drag.spot.y);
        save_settings(app);
    }
    return action;
}

// What one frame's screens asked for: collected while drawing, done after it
// (apply_taps), so nothing is sent, saved or forgotten from inside a draw.
struct ScreenTaps
{
    NavRequest         action = NavRequest::none;
    int32_t           forget = -1;                       // SETTINGS: FORGET this host
    ShaderCheckChoice answer = ShaderCheckChoice::none;  // KEEP / REVERT
    PairScreenPress           pair = PairScreenPress::none;              // PAIR
    int32_t           pair_found = 0;                    // ... the length of the list it was tapped in
    SettingsChange    settings;                          // SETTINGS, the quick menu: what was set
    int32_t           debug_pick = -1;                   // DEBUG: the preview tapped
    bool              files_ok = false;                  // SETTINGS COULD NOT BE READ: OK
    bool              bad_link_ok = false;               // THIS INVITE LINK DOESN'T WORK: OK
    bool              card_ok = false;                   // REMOTE PLAY's card: OK (a guest that couldn't join), CANCEL
    int32_t           room = -1;                         // PUBLIC GAME ROOMS: JOIN ROOM (its place in the list)
    bool              first_start = false;               // FIRST START: START
};

static void apply_taps(App* app, const ScreenTaps* taps)
{
    if (taps->settings.changed)
    {
        app->settings = taps->settings.next;
    }
    if (taps->forget >= 0)
    {
        forget_host(app, taps->forget);
    }
    if (taps->answer != ShaderCheckChoice::none)
    {
        shader_check_answer(app, taps->answer);
    }
    if (taps->debug_pick >= 0)
    {
        debug_preview_open(app, taps->debug_pick);
        return;
    }
    if (taps->bad_link_ok)
    {
        app->screens.bad_link = false;
    }
    if (taps->files_ok)
    {
        app->files.error_open = false;
    }
    if (taps->card_ok)
    {
        app->testing_removed = false;   // (DEBUG's preview of it)
        go_to(app, app->rooms.joined_here ? Screen::rooms : Screen::home);
    }
    if (taps->first_start)
    {
        first_start_finish(app);
        return;
    }
    if (taps->room >= 0)
    {
        rooms_join(app, taps->room);
        return;
    }
    if (taps->action != NavRequest::none)
    {
        SDL_Log("%s on %s", nav_request_name(taps->action), selected_host(app));
    }
    NavRequest paired = pair_tap(app, taps->pair, taps->pair_found);
    handle_action(app, paired != NavRequest::none ? paired : taps->action);
}

// The frame's screens, top to bottom: what the pads are given, the screen
// that is up, then what is over it. What was tapped is done last.
void draw_screen(App* app)
{
    if (app->web.active)
    {
        draw_web_screen(app);
        return;
    }
    ScreenTaps taps;
    taps.settings.next = app->settings;
    NavRequest action = NavRequest::none;
    // The pads take fingers only while nothing covers them.
    bool covered = app->overlays.menu_open || app->overlays.devices_open ||
                   (app->screen == Screen::home && (app->screens.home.sidebar_open || app->screens.home.menu_open));
    app->ui.fingers = covered ? nullptr : &app->input.fingers;
    // A real gamepad lights the pads' parts too (retroui's touch pad takes it as a RetroPad).
    real_gamepad_retropad(&app->input.gamepad, &app->input.gamepad_pad);
    RetroPad keyboard;   // the keyboard lights them too
    real_gamepad_keyboard_retropad(&app->input.gamepad, ImGui::GetIO().WantTextInput, &keyboard);
    retropad_merge(&app->input.gamepad_pad, &keyboard);
    app->ui.lit = &app->input.gamepad_pad;
    app->ui.action_lit = real_gamepad_held(&app->input.gamepad, SDL_GAMEPAD_BUTTON_GUIDE);
    app->input.focus = TouchFocus{};
    app->ui.focus = &app->input.focus;
    // pad_layout_play rebuilds it, but only on a screen whose pad is shown:
    // any other frame sends nothing held.
    app->input.touch_pad = RetroPad{};
    app->ui.pad = &app->input.touch_pad;
    // REMOTE PLAY: the touch controls hide while a real gamepad is connected,
    // until the gamepad's square or the quick menu says otherwise.
    touch_controls_follow(app);
    bool show_touch = touch_controls_shown(app) || app->screens.touch_pad.editor.active;
    if (watch_only(app))
    {
        show_touch = false;   // only watching (a guest, or no GAMEPAD from this host): no pad there
    }
    HomeHost shown[MAX_SHOWN_HOSTS];
    int32_t shown_count = home_hosts(app, shown);
    int32_t order[MAX_SHOWN_HOSTS] = {};   // the lists' rows: the hosts by name
    hosts_by_name(&app->hosts, order, shown_count);
    PadLink link = current_link(app);
    follow_devices(app);
    // The ports' tabs follow the host's list before anything is drawn (u12).
    if (app->screen == Screen::gamepad || app->screen == Screen::remote_play)
    {
        bool known = false;
        std::vector<NetDevice>* list = ports_list(app, &known);
        ports_widget_update(&app->screens.ports, list, known, &link, SDL_GetTicks());
    }
    else if (app->screens.ports.known)
    {
        ports_widget_reset(&app->screens.ports);
    }
    if (app->screens.touch_pad.editor.active)
    {
        touch_pad_set_words(&app->screens.touch_pad, &app->strings);
    }
    touch_ui_begin_screen(&app->ui, "##screen");
    switch (app->screen)
    {
        case Screen::home:
            action = home_screen_draw(&app->screens.home, &app->ui, &app->strings, shown, order, shown_count, hosts_unpaired_count(&app->hosts));
            break;
        case Screen::pair:
            action = draw_pair(app, &taps.pair, &taps.pair_found);
            break;
        case Screen::gamepad:
            action = gamepad_screen_draw(&app->ui, &app->strings, hosts_pad_port(&app->hosts), &link,
                                         &app->screens.touch_pad.layouts, &app->screens.touch_pad.editor);
            break;
        case Screen::remote_play:
            action = draw_remote_play(app, &link, show_touch);
            break;
        case Screen::debug:
            action = draw_debug(app, &taps.debug_pick);
            break;
        case Screen::rooms:
            action = draw_rooms(app, &taps.room);
            break;
        case Screen::first_start:
        {
            FirstStartPress press = first_start_screen_draw(&app->screens.first_start, &app->ui, &app->strings, &app->settings,
                                                            &taps.settings, first_start_guide(app, false),
                                                            !PICCOLETTO_MOBILE || app->screens.keyboard_there);
            taps.first_start = press == FirstStartPress::start;
            action = press == FirstStartPress::rotate ? NavRequest::rotate : NavRequest::none;
            break;
        }
        case Screen::settings:
        {
            // (Row i is known host order[i], as HOME lists them.)
            SettingsPairedRow rows[MAX_SHOWN_HOSTS];
            char granted[MAX_SHOWN_HOSTS][CAPS_TEXT_MAX];
            for (int32_t i = 0; i < shown_count; i++)
            {
                const KnownHost* host = &app->hosts.known.list[static_cast<size_t>(order[i])];
                pair_caps_text(&app->strings, host->granted, granted[i], sizeof(granted[i]));
                rows[i].name = shown[order[i]].name;
                rows[i].kind = net_app_kind_label(host->kind);
                rows[i].granted = granted[i];
                rows[i].beacon = host->beacon.c_str();
            }
            action = settings_screen_draw(&app->screens.settings, &app->ui, &app->strings, &app->settings, &taps.settings,
                                          PICCOLETTO_VERSION, rows, shown_count, &taps.forget);
            taps.forget = taps.forget >= 0 && taps.forget < shown_count ? order[taps.forget] : -1;
            break;
        }
    }
    if ((app->screen == Screen::gamepad || app->screen == Screen::remote_play) && !app->screens.touch_pad.editor.active)
    {
        // CONNECTING, RECONNECTING: on REMOTE PLAY's picture the effect plays
        // there (only its words here); over GAMEPAD's pad, RECONNECTING whole.
        bool picture = app->screen == Screen::remote_play && app->stream.view.drawn;
        held_connecting_draw(&app->stream.held, &app->ui, &app->strings, picture ? &app->stream.view : nullptr,
                             &app->screens.hud.squares);
        draw_pause_banner(app);
    }
    draw_trust_strip(app);
    if (app->screen == Screen::remote_play)
    {
        WatchCard card = watch_card_state(app);
        taps.card_ok = card.shown && draw_watch_card(app, &card);
        draw_headless_card(app, show_touch, SDL_GetTicks());
    }
    // A guest link that doesn't check out (open_link), over any screen until OK.
    if (app->screens.bad_link && !taps.card_ok)
    {
        WatchCard card;
        card.shown = true;
        card.title = piccoletto_text(&app->strings, Str::card_bad_link);
        card.line = piccoletto_text(&app->strings, Str::card_bad_link_line);
        card.failed = true;
        card.ok_id = "##bad_link_ok";
        taps.bad_link_ok = draw_watch_card(app, &card);
    }
    // A settings file that could not be read, over any screen until OK.
    if (app->files.error_open && !taps.card_ok)
    {
        char line[320] = {};
        if (app->files.error_files[0] != '\0')
        {
            std::snprintf(line, sizeof(line), piccoletto_text(&app->strings, Str::files_error_line), app->files.error_files);
        }
        if (app->files.error_identity)
        {
            size_t used = std::strlen(line);
            std::snprintf(line + used, sizeof(line) - used, "%s%s", used > 0 ? " " : "",
                          piccoletto_text(&app->strings, Str::files_error_identity));
        }
        WatchCard card;
        card.shown = true;
        card.title = piccoletto_text(&app->strings, Str::files_error_title);
        card.line = line;
        card.failed = true;
        card.ok_id = "##files_ok";
        taps.files_ok = draw_watch_card(app, &card);
    }
    touch_ui_end_screen();
    // The ports' tabs over the pads (whatever it grants: read only), down
    // while the sheet or DEVICES covers them.
    if (app->screen == Screen::gamepad || app->screen == Screen::remote_play)
    {
        ports_widget_draw_tabs(&app->screens.ports, &app->ui, &app->strings, app->overlays.menu_open || app->overlays.devices_open, SDL_GetTicks());
    }
    // SETTINGS' THEME list above SETTINGS.
    if (app->screen == Screen::settings && app->screens.settings.theme_list_open)
    {
        settings_screen_draw_theme_list(&app->screens.settings, &app->ui, &app->strings, &app->settings, &taps.settings);
    }
    // FIRST START: THEME's list above it, then the button guide's line.
    if (app->screen == Screen::first_start && app->screens.first_start.theme_list_open)
    {
        first_start_screen_draw_theme_list(&app->screens.first_start, &app->ui, &app->strings, &app->settings, &taps.settings);
    }
    if (app->screen == Screen::first_start)
    {
        first_start_guide(app, true);
    }
    // HOME's sidebar (landscape) the same way, above HOME.
    if (app->screen == Screen::home && app->screens.home.sidebar_open)
    {
        touch_ui_begin_overlay(&app->ui, "##sidebar_window");
        home_sidebar_draw(&app->screens.home, &app->ui, &app->strings, shown, order, shown_count);
        touch_ui_end_screen();
    }
    // ☰'s MENU above HOME (and above the hosts' sidebar). It is opened from
    // several places (☰, DEBUG's preview): it slides in from the first frame
    // it is drawn.
    bool home_menu_shown = app->screen == Screen::home && app->screens.home.menu_open;
    if (home_menu_shown && !app->screens.home.menu_was_shown)
    {
        touch_sidebar_open(&app->screens.home.menu_sidebar, SDL_GetTicks());
    }
    app->screens.home.menu_was_shown = home_menu_shown;
    if (home_menu_shown)
    {
        NavRequest picked = home_menu_draw(&app->screens.home, &app->ui, &app->strings, SDL_GetTicks());
        action = picked != NavRequest::none ? picked : action;
    }
    // DEVICES over the pads (the game shows through, dimmed). A window under
    // it takes the taps away from the screen; the board reads them itself.
    if (app->overlays.devices_open && !app->overlays.menu_open)
    {
        touch_ui_begin_overlay(&app->ui, "##devices_window");
        // The pads dimmed behind it (the board doesn't dim on its own).
        touch_ui_rect(&app->ui, 0.0f, 0.0f, touch_ui_width(&app->ui), touch_ui_height(&app->ui), 0x50000000u);
        touch_ui_end_screen();
        bool known = false;
        std::vector<NetDevice>* list = ports_list(app, &known);
        NavRequest board = ports_widget_draw_board(&app->screens.ports, &app->ui, &app->strings, SDL_GetTicks(), list, known);
        action = board != NavRequest::none ? board : action;
    }
    // The quick menu in its own window above the screen (touch_sidebar opens
    // it): the screen behind takes no taps.
    if (app->overlays.menu_open)
    {
        QuickMenuState input;
        input.current = app->screen;
        input.host = selected_host(app);
        input.online = app->hosts.link.status == LinkStatus::ready;
        input.other_mode = screen_offered(app, app->screen == Screen::remote_play ? Screen::gamepad : Screen::remote_play);
        input.devices = selected_full_access(app);
        input.touch_toggle = app->screen == Screen::remote_play && !watch_only(app);
        input.touch_shown = show_touch;
        input.stats = app->screen == Screen::remote_play;
        input.stats_shown = app->settings.statistics != STATISTICS_OFF;
        if (app->screen == Screen::remote_play && hosts_streaming(&app->hosts) && hosts_headless_offered(&app->hosts))
        {
            if (!app->hosts.stream.headless_on)
            {
                input.headless = HeadlessItem::go;
            }
            else if (app->hosts.stream.headless_yours)
            {
                input.headless = HeadlessItem::give_back;
            }
        }
        if (app->screen == Screen::remote_play)
        {
            input.start_console = hosts_console_offered(&app->hosts);
            if (app->testing && app->hosts.stream.console_offer.number != 0)
            {
                input.start_console = app->hosts.stream.console_offer.short_name.c_str();   // (DEBUG's example)
            }
        }
        uint32_t pause_causes = 0;
        input.pause = hosts_pause(&app->hosts, &pause_causes);
        input.paused = (pause_causes & NET_PAUSE_USER) != 0;
        action = quick_menu_draw(&app->overlays.quick_menu, &app->ui, &app->strings, &input, &app->settings, &taps.settings);
    }
    // A preset too slow for this phone: KEEP / REVERT above everything (the
    // quick menu too: the preset may have been stepped to from it).
    if (app->screen == Screen::remote_play && app->shaders.check.state == ShaderCheckState::asking)
    {
        ShaderCheckText words;
        words.title = piccoletto_text(&app->strings, Str::shader_slow_title);
        words.speed = piccoletto_text(&app->strings, Str::shader_slow_text);
        words.question = piccoletto_text(&app->strings, Str::shader_slow_question);
        words.keep = piccoletto_text(&app->strings, Str::shader_slow_keep);
        words.revert = piccoletto_text(&app->strings, Str::shader_slow_revert_n);
        const char* name = piccoletto_shader_label(&app->strings, app->settings.shader_gl, app->settings.shader);
        taps.answer = shader_check_view_draw_sheet(&app->ui, &words, name, 1e9 / app->shaders.check.measured_ns,
                                                   display_hz(app), app->shaders.check_asked_ms, SDL_GetTicks());
    }
    taps.action = action;
    apply_taps(app, &taps);
}
