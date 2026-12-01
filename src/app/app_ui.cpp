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

#include <cstdio>
#include <cstring>
#include <vector>

#include <SDL3/SDL.h>

#include "gamepad_screen.h"
#include "home_screen.h"
#include "hosts.h"
#include "imgui.h"
#include "piccoletto_text.h"
#include "piccoletto_version.h"
#include "ports_widget.h"
#include "quick_menu.h"
#include "real_gamepad.h"
#include "remote_play_screen.h"
#include "retropad.h"
#include "settings_screen.h"
#include "shader_check_view.h"
#include "shader_presets.h"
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
    bool        failed = false;   // with an OK button
    const char* ok_id = "##guest_ok";
};

// What the card says this frame (and the clock of its few seconds).
static WatchCard watch_card_state(App* app)
{
    const Localization* strings = &app->strings;
    WatchCard card;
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
        Str title = app->hosts.guest.ended ? Str::card_stream_ended
                    : app->hosts.link.refusal == NetClientRefusal::guest_full ? Str::card_session_full : Str::card_couldnt_join;
        card.title = piccoletto_text(strings, title);
        card.line = piccoletto_text(strings, hosts_failure_text(&app->hosts));
    }
    else if (app->hosts.link.status != LinkStatus::ready)
    {
        card.title = piccoletto_text(strings, Str::card_joining);
        card.line = piccoletto_text(strings, Str::card_connecting);
        app->screens.guest_ready_at = 0;
    }
    else
    {
        if (app->screens.guest_ready_at == 0)
        {
            app->screens.guest_ready_at = SDL_GetTicks();
        }
        bool play = app->hosts.guest.level == NetGuestLevel::play;
        bool port = app->hosts.guest.port != NET_GUEST_NO_PORT;
        // Shown 4 s after joining, and again whenever it changes.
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
        card.line = piccoletto_text(strings, !play ? Str::card_watch_only : (port ? Str::card_pad_plays : Str::card_no_port));
    }
    card.shown = true;
    return card;
}

// Draws it; true when OK was tapped.
static bool draw_watch_card(App* app, const WatchCard* card)
{
    const char* title = card->title;
    const char* line = card->line;
    bool failed = card->failed;
    // The card is as wide as its text, up to the screen; a line too long for
    // that is broken in two at a space.
    float width = touch_ui_width(&app->ui);
    float height = touch_ui_height(&app->ui);
    float widest = width - 32.0f;
    char first[160];
    std::snprintf(first, sizeof(first), "%s", line);
    const char* second = "";
    if (touch_ui_text_width(&app->ui, first, TouchText::normal) > widest - 16.0f)
    {
        // The last space whose first half fits.
        size_t length = std::strlen(line);
        for (size_t cut = length; cut > 0; cut--)
        {
            if (line[cut] != ' ')
            {
                continue;
            }
            std::snprintf(first, sizeof(first), "%.*s", static_cast<int>(cut), line);
            if (touch_ui_text_width(&app->ui, first, TouchText::normal) <= widest - 16.0f)
            {
                second = line + cut + 1;
                break;
            }
        }
        if (second[0] == '\0')
        {
            std::snprintf(first, sizeof(first), "%s", line);   // no space that helps: as it is
        }
    }
    float text_width = touch_ui_text_width(&app->ui, title, TouchText::big);
    float first_width = touch_ui_text_width(&app->ui, first, TouchText::normal);
    float second_width = touch_ui_text_width(&app->ui, second, TouchText::normal);
    text_width = first_width > text_width ? first_width : text_width;
    text_width = second_width > text_width ? second_width : text_width;
    float card_width = text_width + 16.0f < 220.0f ? 220.0f : text_width + 16.0f;
    card_width = card_width > widest ? widest : card_width;
    float line_height = touch_ui_text_height(&app->ui, TouchText::normal) + 3.0f;
    float lines_height = second[0] != '\0' ? 2.0f * line_height : line_height;
    float card_height = 28.0f + lines_height + (failed ? 32.0f : 6.0f);
    float x = (width - card_width) / 2.0f;
    float y = (height - card_height) / 2.0f;
    touch_ui_rect(&app->ui, x, y, card_width, card_height, app->ui.palette.panel_face);
    touch_ui_text(&app->ui, x + 8.0f, y + 8.0f, title, app->ui.palette.text_highlight, TouchText::big);
    uint32_t dim = (app->ui.palette.text & 0x00FFFFFFu) | 0xB0000000u;
    touch_ui_text(&app->ui, x + 8.0f, y + 28.0f, first, dim, TouchText::normal);
    if (second[0] != '\0')
    {
        touch_ui_text(&app->ui, x + 8.0f, y + 28.0f + line_height, second, dim, TouchText::normal);
    }
    return failed && touch_ui_button(&app->ui, card->ok_id, x + card_width - 68.0f, y + card_height - 26.0f, 60.0f, 20.0f,
                                     piccoletto_text(&app->strings, Str::common_ok), TouchButton::primary, TouchText::normal);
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
        static const char* const NAMES[] = {"8BITDO SN30 1", "MY PHONE 1", "ANA'S PHONE 1", "KEYBOARD 1"};
        static const uint8_t PORTS[] = {1, 2, 4, 1};
        for (uint32_t i = 0; i < 4; i++)
        {
            NetDevice device;
            device.controller = i;
            device.kind = i == 3 ? NetDeviceKind::keyboard : (i == 0 ? NetDeviceKind::gamepad : NetDeviceKind::network);
            device.ports = PORTS[i];
            device.owner = i == 1 ? NetDeviceOwner::yours : (i == 2 ? NetDeviceOwner::other : NetDeviceOwner::host);
            device.name = NAMES[i];
            example->push_back(device);
        }
    }
    *known = true;
    return example;
}

// --- The frame --------------------------------------------------------------

// The canvas: REMOTE PLAY's picture, as big as its shape allows; nothing
// else (the page draws the rest, and hides the canvas outside the modes).
static void draw_web_screen(App* app)
{
    touch_ui_begin_screen(&app->ui, "##screen");
    if (app->screen == Screen::remote_play)
    {
        remote_play_screen_draw_picture(&app->ui, &app->stream.shape);
    }
    touch_ui_end_screen();
}

// What one frame's screens asked for: collected while drawing, done after it
// (apply_taps), so nothing is sent, saved or forgotten from inside a draw.
struct ScreenTaps
{
    NavRequest         action = NavRequest::none;
    int32_t           forget = -1;                       // SETTINGS: FORGET this host
    PortsWidgetAction  move;                              // DEVICES: put a device on a port
    bool              move_example = false;              // ... in the example list (--screen devices)
    ShaderCheckChoice answer = ShaderCheckChoice::none;  // KEEP / REVERT
    PairScreenPress           pair = PairScreenPress::none;              // PAIR
    int32_t           pair_found = 0;                    // ... the length of the list it was tapped in
    SettingsChange    settings;                          // SETTINGS, the quick menu: what was set
    int32_t           debug_pick = -1;                   // DEBUG: the preview tapped
    bool              files_ok = false;                  // SETTINGS COULD NOT BE READ: OK
    bool              card_ok = false;                   // REMOTE PLAY's card: OK (a guest that couldn't join)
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
    if (taps->move.move && taps->move_example)
    {
        // The example list: moved here (-1 = on no port: out of the list's ports).
        app->screens.example_devices[static_cast<size_t>(taps->move.index)].ports =
            static_cast<uint8_t>(taps->move.port < 0 ? 0u : 1u << taps->move.port);
    }
    else if (taps->move.move && taps->move.index >= 0 && taps->move.index < static_cast<int32_t>(app->hosts.ports.devices.size()))
    {
        hosts_move_device(&app->hosts, &app->hosts.ports.devices[static_cast<size_t>(taps->move.index)], taps->move.port);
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
    if (taps->files_ok)
    {
        app->files.error_open = false;
    }
    if (taps->card_ok)
    {
        go_to(app, Screen::home);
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
    bool covered = app->overlays.menu_open || app->overlays.devices_open || (app->screen == Screen::home && app->screens.home.sidebar_open);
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
    app->input.touch_pad = RetroPad{};
    app->ui.pad = &app->input.touch_pad;
    // REMOTE PLAY: the touch controls hide while a real gamepad is connected (unless shown from the sheet).
    bool gamepad_connected = real_gamepad_connected(&app->input.gamepad);
    bool show_touch = !gamepad_connected || app->input.touch_with_gamepad || app->screens.touch_pad.editor.active;
    if (watch_only(app))
    {
        show_touch = false;   // only watching (a guest, or no GAMEPAD from this host): no pad there
    }
    HomeHost shown[MAX_SHOWN_HOSTS];
    int32_t shown_count = home_hosts(app, shown);
    PadLink link = current_link(app);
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
    touch_ui_begin_screen(&app->ui, "##screen");
    switch (app->screen)
    {
        case Screen::home:
            action = home_screen_draw(&app->screens.home, &app->ui, &app->strings, shown, shown_count, hosts_unpaired_count(&app->hosts));
            break;
        case Screen::pair:
            action = draw_pair(app, &taps.pair, &taps.pair_found);
            break;
        case Screen::gamepad:
            action = gamepad_screen_draw(&app->ui, &app->strings, hosts_pad_port(&app->hosts), &link,
                                         selected_allows(app, NET_CAP_STREAM), &app->screens.touch_pad.layouts, &app->screens.touch_pad.editor);
            break;
        case Screen::remote_play:
            action = remote_play_screen_draw(&app->ui, &app->strings, selected_host(app), hosts_pad_port(&app->hosts), &link,
                                             selected_allows(app, NET_CAP_STREAM), show_touch, &app->stream.shape, &app->screens.touch_pad.layouts,
                                             &app->screens.touch_pad.editor);
            break;
        case Screen::debug:
            action = draw_debug(app, &taps.debug_pick);
            break;
        case Screen::settings:
        {
            const char* names[MAX_SHOWN_HOSTS];
            for (int32_t i = 0; i < shown_count; i++)
            {
                names[i] = shown[i].name;
            }
            action = settings_screen_draw(&app->screens.settings, &app->ui, &app->strings, &app->settings, &taps.settings,
                                          PICCOLETTO_VERSION, names, shown_count, &taps.forget);
            break;
        }
    }
    if ((app->screen == Screen::gamepad || app->screen == Screen::remote_play) && !app->screens.touch_pad.editor.active)
    {
        draw_pause_banner(app);
    }
    draw_trust_strip(app);
    if (app->screen == Screen::remote_play)
    {
        WatchCard card = watch_card_state(app);
        taps.card_ok = card.shown && draw_watch_card(app, &card);
    }
    // A settings file that could not be read, over any screen until OK.
    if (app->files.error_open && !taps.card_ok)
    {
        char line[160];
        std::snprintf(line, sizeof(line), piccoletto_text(&app->strings, Str::files_error_line), app->files.error_files);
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
    // HOME's sidebar (landscape) the same way, above HOME.
    if (app->screen == Screen::home && app->screens.home.sidebar_open)
    {
        touch_ui_begin_overlay(&app->ui, "##sidebar_window");
        home_sidebar_draw(&app->screens.home, &app->ui, &app->strings, shown, shown_count);
        touch_ui_end_screen();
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
        NavRequest board = ports_widget_draw_board(&app->screens.ports, &app->ui, &app->strings, SDL_GetTicks(), list, known,
                                                   &taps.move);
        action = board != NavRequest::none ? board : action;
        taps.move_example = list == &app->screens.example_devices;
    }
    // The quick menu in its own window above the screen: the screen behind takes no taps.
    if (app->overlays.menu_open)
    {
        touch_ui_begin_overlay(&app->ui, "##quick_menu_window");
        QuickMenuState input;
        input.current = app->screen;
        input.host = selected_host(app);
        input.online = app->hosts.link.status == LinkStatus::ready;
        input.other_mode = screen_offered(app, app->screen == Screen::remote_play ? Screen::gamepad : Screen::remote_play);
        input.devices = selected_full_access(app);
        input.touch_toggle = app->screen == Screen::remote_play && gamepad_connected && !watch_only(app);
        input.touch_shown = show_touch;
        if (app->screen == Screen::remote_play && hosts_streaming(&app->hosts))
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
        uint32_t pause_causes = 0;
        input.pause = hosts_pause(&app->hosts, &pause_causes);
        input.paused = (pause_causes & NET_PAUSE_USER) != 0;
        action = quick_menu_draw(&app->overlays.quick_menu, &app->ui, &app->strings, &input, &app->settings, &taps.settings);
        touch_ui_end_screen();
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
