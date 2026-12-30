// SDL's events, the real gamepad on the screens (navigation, the holds for
// HOME and the quick menu), and this phone's pad sent to the host.

#include "app_input.h"
#include "app.h"

#include "app_files.h"
#include "app_hosts.h"
#include "app_ui.h"
#include "app_ui_modes.h"
#include "platform.h"

#include <string>

#include <SDL3/SDL.h>

#include "app_links.h"
#include "app_shell.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "input_hold.h"
#include "net_input.h"
#include "real_gamepad.h"
#include "retropad.h"
#include "touch_fingers.h"
#include "touch_pad.h"

// --- Events -----------------------------------------------------------------

// How often a phone asks whether a real keyboard is there (the button guide's line).
constexpr uint64_t KEYBOARD_ASK_MS = 2000;

void handle_events(App* app)
{
    if (PICCOLETTO_MOBILE && SDL_GetTicks() >= app->screens.keyboard_asked_ms)
    {
        app->screens.keyboard_asked_ms = SDL_GetTicks() + KEYBOARD_ASK_MS;
        app->screens.keyboard_there = platform_has_keyboard();
    }
    SDL_Event event;
    while (SDL_PollEvent(&event))
    {
        bool typing = ImGui::GetIO().WantTextInput;
        app_shell_process_event(&app->shell, &event);
        const ImGuiIO& io = ImGui::GetIO();
        touch_fingers_event(&app->input.fingers, &event, io.DisplaySize.x, io.DisplaySize.y);
        real_gamepad_event(&app->input.gamepad, &event);
        if (event.type == SDL_EVENT_QUIT)
        {
            app->running = false;
        }
        // Android may kill the app in the background without a word: what
        // is only written when a screen is left (SETTINGS, EDIT LAYOUT) goes
        // to disk now.
        if (event.type == SDL_EVENT_DID_ENTER_BACKGROUND)
        {
            save_settings(app);
            touch_pad_save(&app->screens.touch_pad);
        }
        // A link handed to the app while it runs (Android: piccoletto://pair,
        // PiccolettoActivity; the desktop: text dropped on the window).
        if ((event.type == SDL_EVENT_DROP_TEXT || event.type == SDL_EVENT_DROP_FILE) && event.drop.data != nullptr)
        {
            if (app_links_is_link(event.drop.data, "piccoletto"))
            {
                app_links_push(&app->links, event.drop.data);   // with the ones a later launch hands over
            }
            else
            {
                open_link(app, event.drop.data);   // another form of link (a guest link's web address)
            }
        }
        if (event.type == SDL_EVENT_KEY_DOWN)
        {
            app->screens.guide_gamepad = false;   // the button guide shows the keyboard's keys
        }
        // Escape in a text field is the field's (it stops editing).
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat &&
            (event.key.scancode == SDL_SCANCODE_AC_BACK || (event.key.key == SDLK_ESCAPE && !typing)))
        {
            go_back(app);
        }
    }
    // piccoletto:// links: dropped, or handed over by a later launch.
    std::string link;
    while (app_links_next(&app->links, &link))
    {
        open_link(app, link.c_str());
    }
}

// --- The real gamepad outside play ------------------------------------------

// The real gamepad outside play (Andrés: the SHIELD's touch can't be used):
// ImGui's gamepad navigation on every screen but the pads (d-pad / stick
// move the focus, A presses, B goes back), and the keyboard's the same way; on
// GAMEPAD and REMOTE PLAY both play (the arrows and Enter reached the HUD's
// squares over the game: Andrés, 2026-12-25), Escape opens the quick menu, and
// a long press of BACK (INPUT_LONG_PRESS_MS, piccolo's
// time) goes to HOME, of START opens the quick menu.
void update_gamepad_ui(App* app, uint64_t now_ms)
{
    RealGamepad* pads = &app->input.gamepad;
    if (pads->changed)
    {
        // Only ours (devices that aren't gamepads left out) drive ImGui.
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, pads->open, pads->count);
        pads->changed = false;
    }
    bool on_pad = (app->screen == Screen::gamepad || app->screen == Screen::remote_play) && !app->overlays.menu_open &&
                  !app->overlays.devices_open && !app->screens.touch_pad.editor.active;
    ImGuiIO& io = ImGui::GetIO();
    if (on_pad)
    {
        io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard);
        if (input_hold_update(&app->input.back_hold, real_gamepad_held(pads, SDL_GAMEPAD_BUTTON_BACK), now_ms, INPUT_LONG_PRESS_MS))
        {
            SDL_Log("BACK held: HOME");
            leave_mode(app);
        }
        // Holding START opens the quick menu (START reaches the host
        // meanwhile: the game may pause, which fits a menu opening).
        // While HEADLESS MODE's card shows, it takes the hold instead (send_pad).
        if (input_hold_update(&app->input.start_hold, real_gamepad_held(pads, SDL_GAMEPAD_BUTTON_START), now_ms, INPUT_LONG_PRESS_MS))
        {
            if (!headless_card_shown(app, now_ms))
            {
                SDL_Log("START held: quick menu");
                open_menu(app);
            }
        }
        return;
    }
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad | ImGuiConfigFlags_NavEnableKeyboard;
    if (input_hold_fired(&app->input.back_hold) && real_gamepad_held(pads, SDL_GAMEPAD_BUTTON_BACK))
    {
        return;   // the BACK that just left a pad: not a press here
    }
    if (input_hold_fired(&app->input.start_hold))
    {
        if (real_gamepad_held(pads, SDL_GAMEPAD_BUTTON_START))
        {
            return;   // the START that opened the quick menu: not a press here
        }
        input_hold_reset(&app->input.start_hold);
    }
    input_hold_reset(&app->input.back_hold);
    if (pads->pressed != 0)
    {
        app->screens.guide_gamepad = true;   // the button guide shows the gamepad's buttons
    }
    if (real_gamepad_pressed(pads, SDL_GAMEPAD_BUTTON_EAST) || real_gamepad_pressed(pads, SDL_GAMEPAD_BUTTON_BACK))
    {
        go_back(app);
    }
    else if (app->screen == Screen::first_start && !app->screens.first_start.theme_list_open &&
             real_gamepad_pressed(pads, SDL_GAMEPAD_BUTTON_START))
    {
        first_start_finish(app);   // the button guide's START START
    }
}

// --- REMOTE PLAY's touch controls -------------------------------------------

// Once a frame: a gamepad plugged in or gone decides again.
void touch_controls_follow(App* app)
{
    bool there = real_gamepad_connected(&app->input.gamepad);
    if (there != app->input.gamepad_there)
    {
        app->input.touch_controls = TouchControls::automatic;
    }
    app->input.gamepad_there = there;
}

bool touch_controls_shown(const App* app)
{
    switch (app->input.touch_controls)
    {
        case TouchControls::shown:  return true;
        case TouchControls::hidden: return false;
        case TouchControls::automatic: break;
    }
    return !real_gamepad_connected(&app->input.gamepad);
}

void touch_controls_toggle(App* app)
{
    app->input.touch_controls = touch_controls_shown(app) ? TouchControls::hidden : TouchControls::shown;
}

// --- The pad to the host ----------------------------------------------------

constexpr int32_t START_TAP_FRAMES = 6;   // about 100 ms: a tap the host can't miss

// This phone's pad to the connected host, once a frame: the touch pad's
// parts held and the real gamepads, on GAMEPAD / REMOTE PLAY while they're
// played (not under the sheet or in EDIT LAYOUT: then nothing is held, so
// what was held is let go).
void send_pad(App* app, double now)
{
    bool playing = (app->screen == Screen::gamepad || app->screen == Screen::remote_play) && !app->overlays.menu_open &&
                   !app->overlays.devices_open && !app->screens.touch_pad.editor.active && !watch_only(app);
    RetroPad pad;
    if (playing)
    {
        pad = app->input.touch_pad;
        RetroPad gamepad;
        real_gamepad_retropad(&app->input.gamepad, &gamepad);
        retropad_merge(&pad, &gamepad);
        RetroPad keyboard;
        real_gamepad_keyboard_retropad(&app->input.gamepad, ImGui::GetIO().WantTextInput, &keyboard);
        retropad_merge(&pad, &keyboard);
        if (app->web.active)
        {
            RetroPad page;   // the page's touch pad (its RetroPad bits; 16 = the quick menu, not sent)
            page.buttons = static_cast<uint16_t>(app->web.pad_bits & 0xFFFFu);
            retropad_merge(&pad, &page);
        }
    }
    // HEADLESS MODE's card: START held on whatever plays, the touch pad and the
    // keyboard too (only a gamepad's counted: Andrés, 2026-12-25). That START
    // is the card's, not the game's, which paused with it (Andrés,
    // 2026-12-25): it isn't sent until it's let go, and a short one reaches
    // the game then, as a tap.
    uint64_t now_ms = SDL_GetTicks();
    constexpr uint32_t START = 1u << static_cast<uint32_t>(RetroPadButton::start);
    bool start = (pad.buttons & START) != 0;
    bool card = headless_card_shown(app, now_ms);
    bool card_start = start && (card || app->input.headless_hold.down);   // (until it's let go, the card gone or not)
    InputTapHoldEvent pressed = input_tap_hold_update(&app->input.headless_hold, card_start, now_ms, INPUT_LONG_PRESS_MS);
    if (card_start)
    {
        pad.buttons = static_cast<uint16_t>(pad.buttons & ~START);
    }
    if (pressed == InputTapHoldEvent::hold)
    {
        SDL_Log("START held: HEADLESS MODE (its card)");
        hosts_go_headless(&app->hosts, true);
        app->screens.headless_card_since = 0;
        app->testing_headless_card = false;
    }
    else if (pressed == InputTapHoldEvent::tap && playing)
    {
        app->input.start_frames = START_TAP_FRAMES;
    }
    // The page pad's quick menu button: opens the menu on the press.
    uint32_t quick = app->web.pad_bits & WEB_PAD_QUICK_BIT;
    if (app->web.active && quick != 0 && (app->input.web_pad_last & WEB_PAD_QUICK_BIT) == 0 &&
        (app->screen == Screen::gamepad || app->screen == Screen::remote_play))
    {
        open_menu(app);
    }
    app->input.web_pad_last = app->web.pad_bits;
    // Joining at once (Andrés): when the host says our pad isn't on a port,
    // START is tapped for it (START joins on piccolo). Once per connection;
    // leaving (HOME) closes it and the host unplugs the pad. Only on a report
    // sent once the host had our pad (hosts_pad_join_due): one from before
    // may say "no port" while the host puts a returning pad back on its
    // port, and the tap would then reach the game (Andrés, 2026-12-17).
    const Hosts* hosts = &app->hosts;
    if (hosts->link.status != LinkStatus::ready)
    {
        app->input.join_sent = false;
        app->input.start_frames = 0;
    }
    else if (playing && hosts_pad_join_due(hosts, now) && !app->input.join_sent)
    {
        app->input.join_sent = true;
        app->input.start_frames = START_TAP_FRAMES;
        SDL_Log("Network: tapping START to join a port");
    }
    if (app->input.start_frames > 0)
    {
        retropad_press(&pad, RetroPadButton::start);
        app->input.start_frames--;
    }
    stream_latency_sent(&app->stream.latency, hosts_send_pad(&app->hosts, &pad), app->input.read_ns);
    // A finger or the mouse on the picture, for a game that takes one (the DS).
    NetPointerState pointer;
    if (hosts->link.status != LinkStatus::ready)
    {
        app->input.pointer = GamePointer{};
    }
    else if (playing && app->screen == Screen::remote_play)
    {
        game_pointer_update(&app->input.pointer, &app->ui, &app->stream.view, &pointer);
    }
    hosts_send_pointer(&app->hosts, &pointer);
}
