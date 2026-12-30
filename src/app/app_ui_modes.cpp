// Which screen is up: going to one (and what leaving and entering each does:
// saving, connecting, the stream), what a tap asked for (NavRequest), back,
// the quick menu open and closed, links, turning the screen.

#include "app_ui_modes.h"
#include "app.h"

#include "app_debug.h"

#include "app_files.h"
#include "app_hosts.h"
#include "platform.h"

#include <cstdio>
#include <string>

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include "device_name.h"

#include "pair_screen.h"
#include "pairing.h"
#include "quick_menu.h"
#include "stream_view.h"
#include "touch_pad.h"

// --- The quick menu ---------------------------------------------------------

void close_menu(App* app)
{
    if (app->overlays.menu_open && app->overlays.quick_menu.settings_changed)
    {
        save_settings(app);
        app->overlays.quick_menu.settings_changed = false;
    }
    app->overlays.menu_open = false;
}

void open_menu(App* app)
{
    app->overlays.menu_open = true;
    quick_menu_open(&app->overlays.quick_menu);
}

// --- Turning the screen -----------------------------------------------------

// Turns the screen (what that means differs by platform: platform.h).
static void rotate(App* app)
{
    platform_rotate_window(app->shell.window);
}

// --- Going to a screen ------------------------------------------------------

// Leaving SETTINGS: what was set is saved, and the hosts get the name.
static void leave_settings(App* app)
{
    save_settings(app);
    hosts_set_name(&app->hosts, app->settings.phone_name);
    hosts_set_user_name(&app->hosts, app->settings.user_name);
    app->screens.settings.theme_list_open = false;
    app->screens.settings.help_row = -1;
    app->screens.settings.focus_row = -1;
}

// Leaving FIRST START without START (a link, DEBUG's preview): it stays
// not done, for the next plain start; the preview gives the settings back.
static void leave_first_start(App* app)
{
    app->screens.first_start.theme_list_open = false;
    if (app->screens.first_start_preview)
    {
        app->settings = app->screens.first_start_saved;
        app->screens.first_start_preview = false;
    }
}

// FIRST START: the name in the field (the default one when it's empty), and
// DEVICE NAME's own field is prefilled with the default (or, for DEBUG's
// preview, the screen's real default too); the desktop types at once.
static void enter_first_start(App* app)
{
    FirstStartScreen* screen = &app->screens.first_start;
    screen->scroll = 0.0f;
    screen->theme_list_open = false;
    screen->focus_name = !PICCOLETTO_MOBILE;
    if (app->screens.first_start_preview)
    {
        app->screens.first_start_saved = app->settings;
        piccoletto_settings_default_name(screen->name, sizeof(screen->name));
    }
    else
    {
        std::snprintf(screen->name, sizeof(screen->name), "%s", app->settings.phone_name);
    }
}

static void leave_pair(App* app)
{
    hosts_cancel(&app->hosts);   // leaving PAIR stops a pairing that's still running
    pairing_end_shown(&app->hosts); // and takes a shown code down
    app->pair.pairing.beacon.clear();   // a link's beacon is for the PAIR visit the link opened
}

static void leave_remote_play(App* app)
{
    shader_check_end(app);   // an unanswered KEEP / REVERT is REVERT, before any save
    hosts_stream_stop(&app->hosts);   // the host stops sending; the next stream starts black
    stream_view_clear(&app->stream.view);
    if (guest_mode(app))
    {
        // A guest link is for this visit only: leaving forgets it.
        hosts_clear_guest(&app->hosts);
        app->screens.home.selected = hosts_first_shown(&app->hosts);
        app->rooms.joined_here = false;
    }
}

static void enter_pair(App* app)
{
    pair_screen_reset(&app->pair.screen);
    app->pair.screen.mode = PairMode::device;
    pairing_reset(&app->pair.pairing);
    if (app->pair.pairing.beacon.empty())
    {
        app->pair.pairing.beacon = app->settings.beacon;   // BEACON SERVER (a link's beacon wins)
    }
    pairing_follow(&app->hosts);   // what an old try left isn't this visit's (its card, a wrong code)
    app->pair.notice_ms = 0;
}

// The modes talk to the selected host: connected while one is open, and
// REMOTE PLAY asks for the stream.
static void connect_for(App* app, Screen screen)
{
    bool mode = screen == Screen::gamepad || screen == Screen::remote_play;
    if (mode)
    {
        hosts_connect(&app->hosts, app->screens.home.selected);
        hosts_request_devices(&app->hosts);   // the ports' tabs (sent once the link is up)
    }
    else if (screen != app->screen)
    {
        hosts_disconnect(&app->hosts);
    }
    if (screen == Screen::remote_play && app->screen != Screen::remote_play)
    {
        hosts_stream_start(&app->hosts);   // now, or as soon as the connection is ready
    }
}

// What the screen being left holds is saved or stopped, the connection
// follows the new one, then the new one starts.
void go_to(App* app, Screen screen)
{
    app->stream.leaving = false;   // (the noise out of a mode gives way)
    if (screen != app->screen)
    {
        switch (app->screen)
        {
            case Screen::settings:    leave_settings(app); break;
            case Screen::pair:        leave_pair(app); break;
            case Screen::remote_play: leave_remote_play(app); break;
            case Screen::first_start: leave_first_start(app); break;
            case Screen::rooms:       rooms_leave(app); break;
            case Screen::home:
            case Screen::gamepad:
            case Screen::debug:
                break;
        }
    }
    connect_for(app, screen);
    if (app->screens.touch_pad.editor.active)
    {
        touch_pad_edit_end(&app->screens.touch_pad);   // leaving while editing keeps what was done so far
        save_settings(app);   // (and its opacities)
    }
    if (screen == Screen::pair)
    {
        enter_pair(app);
    }
    if (screen == Screen::first_start && app->screen != Screen::first_start)
    {
        enter_first_start(app);
    }
    if (screen == Screen::rooms && app->screen != Screen::rooms)
    {
        rooms_enter(app);
    }
    if (screen != Screen::gamepad && screen != Screen::remote_play)
    {
        app->overlays.devices_open = false;   // (between GAMEPAD and REMOTE PLAY it stays open)
    }
    if (app->screen == Screen::home && screen != Screen::home)
    {
        app->screens.home.menu_open = false;   // leaving HOME closes its MENU
    }
    app->screen = screen;
    close_menu(app);
}

// --- FIRST START ------------------------------------------------------------

// START: the name typed (the default one back when it's empty: decided by
// Claude, 2026-12-17, so START never greys out), FIRST START done and saved,
// the hosts get the name, then HOME. THEME, HD FONT and LANGUAGE were set as
// they were picked. DEBUG's preview only goes back to DEBUG.
void first_start_finish(App* app)
{
    if (app->screens.first_start_preview)
    {
        go_to(app, Screen::debug);
        return;
    }
    char* name = app->screens.first_start.name;
    bool blank = true;
    for (const char* c = name; *c != '\0'; c++)
    {
        blank = blank && *c == ' ';
    }
    if (blank)
    {
        piccoletto_settings_default_name(name, sizeof(app->screens.first_start.name));
    }
    net_device_name_cut_typed(name);   // (the field keeps to it already; one rule)
    piccoletto_settings_set_name(&app->settings, name);
    app->settings.first_start_done = true;
    app->screens.first_start_pending = false;
    save_settings(app);
    hosts_set_name(&app->hosts, app->settings.phone_name);
    SDL_Log("FIRST START: done");
    go_to(app, Screen::home);
}

// --- What a tap asked for ---------------------------------------------------

// What a tap on a screen (or the quick menu) asked for.
void handle_action(App* app, NavRequest action)
{
    switch (action)
    {
        case NavRequest::none:
            break;
        case NavRequest::home:
            leave_mode(app);
            break;
        case NavRequest::debug:
            debug_preview_clear(app);   // (a preview's example data goes)
            if (app->screen == Screen::debug)
            {
                go_to(app, app->screens.debug_back);
            }
            else
            {
                app->screens.debug_back = app->screen == Screen::home ? Screen::home : Screen::settings;
                go_to(app, Screen::debug);
            }
            break;
        case NavRequest::menu:
            if (app->screen == Screen::gamepad || app->screen == Screen::remote_play)
            {
                if (app->overlays.menu_open)
                {
                    close_menu(app);
                }
                else
                {
                    open_menu(app);
                }
            }
            else if (app->screen == Screen::home)
            {
                app->screens.home.sidebar_open = false;
                app->screens.home.menu_open = true;   // ☰'s MENU (as piccolo's phone HOME)
            }
            break;
        case NavRequest::settings:
            go_to(app, Screen::settings);
            break;
        case NavRequest::rotate:
            close_menu(app);
            rotate(app);
            break;
        case NavRequest::pair:
            go_to(app, Screen::pair);
            break;
        case NavRequest::rooms:
            go_to(app, Screen::rooms);
            break;
        case NavRequest::gamepad:
            if (screen_offered(app, Screen::gamepad))
            {
                go_to(app, Screen::gamepad);
            }
            break;
        case NavRequest::remote_play:
            if (screen_offered(app, Screen::remote_play))
            {
                go_to(app, Screen::remote_play);
            }
            break;
        case NavRequest::devices:
            // From the sheet: open it (SETTINGS granted only); from DEVICES: close it.
            close_menu(app);
            app->overlays.devices_open = !app->overlays.devices_open && selected_full_access(app);
            app->screens.ports.view.has_pick = false;   // (ports_widget_open picks, when it should)
            ports_view_open_board(&app->screens.ports.view);   // (slides up from the bottom)
            if (app->overlays.devices_open)
            {
                hosts_request_devices(&app->hosts);
            }
            break;
        case NavRequest::edit_layout:
            close_menu(app);
            pad_editor_open(&app->screens.touch_pad.editor);
            break;
        case NavRequest::edit_done:
            touch_pad_edit_end(&app->screens.touch_pad);
            save_settings(app);   // EDIT LAYOUT's opacities are settings
            break;
        case NavRequest::measure:
            hosts_measure(&app->hosts, app->screens.home.selected);
            break;
        case NavRequest::go_headless:
            close_menu(app);
            hosts_go_headless(&app->hosts, true);
            break;
        case NavRequest::play_on_host:
            close_menu(app);
            hosts_go_headless(&app->hosts, false);
            break;
        case NavRequest::touch_controls:
            touch_controls_toggle(app);
            close_menu(app);
            break;
        case NavRequest::hud:
            piccoletto_settings_toggle_statistics(&app->settings);
            save_settings(app);
            break;
        case NavRequest::fold_squares:
            app->settings.squares_folded = !app->settings.squares_folded;
            save_settings(app);
            break;
        case NavRequest::stats:
            piccoletto_settings_toggle_statistics(&app->settings);
            save_settings(app);
            close_menu(app);
            break;
        case NavRequest::start_console:
            close_menu(app);
            hosts_start_console(&app->hosts);
            break;
        case NavRequest::pause:
            close_menu(app);
            hosts_toggle_pause(&app->hosts);
            break;
    }
}

// --- Back -------------------------------------------------------------------

// The back button (Android's, Escape on the desktop), the owner's rule (u14
// c5/c6): in a mode it opens the quick menu; with something open (the quick
// menu counts) it closes that; PAIR / SETTINGS go back to HOME (DEBUG to
// SETTINGS); on HOME with nothing open the app goes to the background
// (never quits).
void go_back(App* app)
{
    // On the pads back opens the quick menu (LEAVE in it leaves) and back
    // again closes it, as piccolo in a game: everywhere, Android's back and
    // the desktop's Esc as the browser's Esc. (Natively EDIT LAYOUT's back
    // still finishes the edit first.)
    bool on_pads = app->screen == Screen::gamepad || app->screen == Screen::remote_play;
    bool nothing_over = !app->overlays.menu_open && !app->overlays.devices_open;
    bool editing = !app->web.active && app->screens.touch_pad.editor.active;
    if (on_pads && nothing_over && !editing)
    {
        open_menu(app);
        return;
    }
    if (app->web.active && app->screen == Screen::home)
    {
        return;   // the page stays; nothing to leave to
    }
    if (app->overlays.menu_open)
    {
        close_menu(app);
    }
    else if (app->overlays.devices_open)
    {
        app->overlays.devices_open = false;
    }
    else if (app->screen == Screen::home && app->screens.home.menu_open)
    {
        app->screens.home.menu_open = false;
    }
    else if (app->screen == Screen::home && app->screens.home.sidebar_open)
    {
        app->screens.home.sidebar_open = false;
    }
    else if (app->screen == Screen::settings && app->screens.settings.theme_list_open)
    {
        app->screens.settings.theme_list_open = false;
    }
    else if (app->screen == Screen::first_start && app->screens.first_start.theme_list_open)
    {
        app->screens.first_start.theme_list_open = false;
    }
    else if (app->screen == Screen::first_start && app->screens.first_start_preview)
    {
        go_to(app, Screen::debug);   // (DEBUG's preview gives the settings back)
    }
    else if (app->screen == Screen::first_start)
    {
        platform_to_background(app->shell.window);   // nothing is behind it yet
    }
    else if (app->screens.touch_pad.editor.active)
    {
        handle_action(app, NavRequest::edit_done);
    }
    else if (app->screen == Screen::debug)
    {
        go_to(app, app->screens.debug_back);
    }
    else if (app->screen != Screen::home)
    {
        leave_mode(app);
    }
    else
    {
        platform_to_background(app->shell.window);
    }
}

// --- Links ------------------------------------------------------------------

// A link naming a piccolo (net_pair_link.h: the Android intent, a dropped
// text, the browser's '#'). A guest link opens REMOTE PLAY on its game. A
// pair link no longer pairs by itself (since 2026-11-22 the phone shows its
// code): it opens PAIR, and its beacon is the one ENTER A CODE and GENERATE
// PAIRING CODE go through.
void open_link(App* app, const char* link)
{
    // A guest link (design-notes "Guest links"): straight into REMOTE PLAY,
    // watching (and playing when the host gives a seat and a port is free).
    // (Asked before the link is set: setting another one drops the one open.)
    bool same = hosts_guest_is(&app->hosts, link);
    if (hosts_set_guest(&app->hosts, link))
    {
        if (same && app->screen == Screen::remote_play && guest_mode(app))
        {
            return;   // the same link again
        }
        if (app->screen == Screen::remote_play)
        {
            go_to(app, Screen::home);
            hosts_set_guest(&app->hosts, link);
        }
        app->screens.home.selected = HOSTS_GUEST;
        go_to(app, Screen::remote_play);
        return;
    }
    if (net_guest_link_looks_like(link))
    {
        // A guest link whose room doesn't match its token, or cut short:
        // said, never dropped in silence (Andrés, 2026-12-17: JOIN left
        // the page on HOME with nothing said).
        SDL_Log("Network: a guest link that doesn't check out (cut short, mistyped, or its room doesn't match its "
                "token): not joined");
        app->screens.bad_link = true;
        return;
    }
    std::string beacon;
    if (!hosts_link_beacon(link, &beacon))
    {
        SDL_Log("Network: a link that is neither a guest link nor a pairing link: ignored");
        return;
    }
    if (app->screen != Screen::pair)
    {
        go_to(app, Screen::pair);
    }
    app->pair.pairing.beacon = beacon;
}

// Leaving a mode (Andrés, 2026-12-18: "y cuando te desconectas el otro"):
// REMOTE PLAY comes in with CONNECTING (held_connecting.h); going out, its
// picture is lost in noise for HELD_LEAVING_MS before HOME. GAMEPAD, with no
// picture, goes at once.
void leave_mode(App* app)
{
    if (app->screen != Screen::remote_play || app->testing)
    {
        go_to(app, Screen::home);
        return;
    }
    if (!app->stream.leaving)
    {
        app->stream.leaving = true;
        app->stream.leaving_start_ms = SDL_GetTicks();
    }
}
