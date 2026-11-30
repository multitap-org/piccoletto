// Which screen is up: going to one (and what leaving and entering each does:
// saving, connecting, the stream), what a tap asked for (NavAction), back,
// the quick menu open and closed, links, turning the screen.

#include "app_nav.h"

#include "app_files.h"
#include "app_hosts.h"

// --- The quick menu ---------------------------------------------------------

void close_menu(App* app)
{
    if (app->menu_open && app->quick_menu.settings_changed)
    {
        save_settings(app);
        app->quick_menu.settings_changed = false;
    }
    app->menu_open = false;
}

void open_menu(App* app)
{
    app->menu_open = true;
    quick_menu_open(&app->quick_menu);
}

// --- Turning the screen -----------------------------------------------------

// Turns the screen. On the desktop it swaps the window's width and height.
// On a phone the screen follows the phone by itself (unless the system's
// rotation lock is on: SDL asks Android for "full user"); ROTATE locks it to
// the other side, whatever the sensor and the system lock say, until the next
// ROTATE. SDL only passes SDL_HINT_ORIENTATIONS on to Android when the
// window's resizable flag changes, hence the toggle.
static void rotate(App* app)
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(app->shell.window, &width, &height);
#if defined(SDL_PLATFORM_ANDROID)
    const char* other = (width > height) ? "Portrait" : "LandscapeLeft LandscapeRight";
    SDL_SetHint(SDL_HINT_ORIENTATIONS, other);
    SDL_SetWindowResizable(app->shell.window, false);
    SDL_SetWindowResizable(app->shell.window, true);
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
    // The browser: the page locks the screen's orientation (phones, and only
    // in full screen; elsewhere the browser says no and nothing turns).
    (void)app;
    emscripten_run_script(width > height ? "piccoletto_page_rotate('portrait')" : "piccoletto_page_rotate('landscape')");
#else
    SDL_SetWindowSize(app->shell.window, height, width);
#endif
}

// --- Going to a screen ------------------------------------------------------

void go_to(App* app, Screen screen)
{
    if (app->screen == Screen::settings && screen != Screen::settings)
    {
        save_settings(app);
        hosts_set_name(&app->hosts, app->settings.phone_name);
        app->settings_screen.theme_list_open = false;
    }
    if (app->screen == Screen::pair && screen != Screen::pair)
    {
        hosts_cancel(&app->hosts);   // leaving PAIR stops a pairing that's still running
        hosts_end_code(&app->hosts); // and takes a shown code down
    }
    // The modes talk to the selected host: connected while one is open.
    bool mode = screen == Screen::gamepad || screen == Screen::remote_play;
    if (app->screen == Screen::remote_play && screen != Screen::remote_play)
    {
        hosts_stream_stop(&app->hosts);   // the host stops sending; the next stream starts black
        stream_view_clear(&app->stream_view);
        if (guest_mode(app))
        {
            // A guest link is for this visit only: leaving forgets it.
            hosts_clear_guest(&app->hosts);
            app->home.selected = 0;
        }
    }
    if (mode)
    {
        hosts_connect(&app->hosts, app->home.selected);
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
    if (app->editor.active)
    {
        // Leaving while editing keeps what was done so far.
        app->editor.active = false;
        save_layouts(app);
    }
    if (screen == Screen::pair)
    {
        pair_screen_reset(&app->pair);
        app->pair.mode = PairMode::device;
        app->pair_step = PairStep::list;
        app->pair_internet = false;
        app->pair_entered = false;
        app->pair_name.clear();
        app->pair_host = -1;
        app->hosts.pair = PairStatus::idle;   // an old failure isn't this visit's
    }
    if (!mode)
    {
        app->devices_open = false;   // (between GAMEPAD and REMOTE PLAY it stays open)
    }
    app->screen = screen;
    close_menu(app);
}

// --- What a tap asked for ---------------------------------------------------

// What a tap on a screen (or the quick menu) asked for.
void handle_action(App* app, NavAction action)
{
    switch (action)
    {
        case NavAction::none:
            break;
        case NavAction::home:
            go_to(app, Screen::home);
            break;
        case NavAction::menu:
            if (app->screen == Screen::gamepad || app->screen == Screen::remote_play)
            {
                if (app->menu_open)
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
                go_to(app, Screen::settings);
            }
            break;
        case NavAction::rotate:
            close_menu(app);
            rotate(app);
            break;
        case NavAction::pair:
            go_to(app, Screen::pair);
            break;
        case NavAction::gamepad:
            go_to(app, Screen::gamepad);
            break;
        case NavAction::remote_play:
            go_to(app, Screen::remote_play);
            break;
        case NavAction::devices:
            // From the sheet: open it (SETTINGS granted only); from DEVICES: close it.
            close_menu(app);
            app->devices_open = !app->devices_open && selected_full_access(app);
            app->ports.view.has_pick = false;   // DEVICES opens with nothing picked
            ports_view_open_board(&app->ports.view);   // (slides up from the bottom)
            if (app->devices_open)
            {
                hosts_request_devices(&app->hosts);
            }
            break;
        case NavAction::edit_layout:
            close_menu(app);
            app->editor.active = true;
            break;
        case NavAction::edit_done:
            app->editor.active = false;
            save_layouts(app);
            break;
        case NavAction::settings:
            go_to(app, Screen::settings);
            break;
        case NavAction::measure:
            hosts_measure(&app->hosts, app->home.selected);
            break;
        case NavAction::go_headless:
            close_menu(app);
            hosts_go_headless(&app->hosts, true);
            break;
        case NavAction::play_on_host:
            close_menu(app);
            hosts_go_headless(&app->hosts, false);
            break;
        case NavAction::touch_controls:
            app->touch_with_gamepad = !app->touch_with_gamepad;
            close_menu(app);
            break;
        case NavAction::pause:
            close_menu(app);
            hosts_toggle_pause(&app->hosts);
            break;
    }
}

// --- Back -------------------------------------------------------------------

// The back button (Android's, Escape on the desktop): closes the sheet or
// EDIT LAYOUT or HOME's sidebar, else goes back to HOME, else leaves the app.
void go_back(App* app)
{
    bool on_pads = app->screen == Screen::gamepad || app->screen == Screen::remote_play;
    if (app->web.active && on_pads && !app->menu_open && !app->devices_open)
    {
        open_menu(app);   // the browser: Esc opens the page's quick menu (leaving is in it)
        return;
    }
    if (app->web.active && app->screen == Screen::home)
    {
        return;   // the page stays; nothing to leave to
    }
    if (app->menu_open)
    {
        close_menu(app);
    }
    else if (app->devices_open)
    {
        app->devices_open = false;
    }
    else if (app->screen == Screen::home && app->home.sidebar_open)
    {
        app->home.sidebar_open = false;
    }
    else if (app->screen == Screen::settings && app->settings_screen.theme_list_open)
    {
        app->settings_screen.theme_list_open = false;
    }
    else if (app->editor.active)
    {
        handle_action(app, NavAction::edit_done);
    }
    else if (app->screen != Screen::home)
    {
        go_to(app, Screen::home);
    }
    else
    {
        app->running = false;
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
    if (hosts_set_guest(&app->hosts, link))
    {
        if (app->screen == Screen::remote_play && guest_mode(app))
        {
            return;   // the same link again
        }
        if (app->screen == Screen::remote_play)
        {
            go_to(app, Screen::home);
            hosts_set_guest(&app->hosts, link);
        }
        app->home.selected = HOSTS_GUEST;
        go_to(app, Screen::remote_play);
        return;
    }
    std::string beacon;
    if (!hosts_link_beacon(link, &beacon))
    {
        return;
    }
    if (app->screen != Screen::pair)
    {
        go_to(app, Screen::pair);
    }
    app->pair_beacon = beacon;
}
