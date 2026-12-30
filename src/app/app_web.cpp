// The browser shell (web_shell.h): the page has the controls; what it asked
// for runs here, and the app's state goes back to it once a frame.

#include "app_web.h"
#include "app.h"

#include "app_files.h"
#include "app_hosts.h"
#include "app_ui_modes.h"
#include "app_pair.h"
#include "app_shaders.h"
#include "app_stream.h"

#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "device_name.h"
#include "hosts.h"
#include "piccoletto_settings.h"
#include "piccoletto_text.h"
#include "piccoletto_theme.h"
#include "retro_ui_theme.h"
#include "piccoletto_version.h"
#include "picture_settings.h"
#include "shader_presets.h"
#include "stream_stats.h"
#include "web_shell.h"

// --- Names for the page -----------------------------------------------------

static const char* screen_name(Screen screen)
{
    switch (screen)
    {
        case Screen::home:        return "home";
        case Screen::pair:        return "pair";
        case Screen::gamepad:     return "gamepad";
        case Screen::remote_play: return "remote_play";
        case Screen::settings:    return "settings";
        case Screen::debug:       return "debug";
        case Screen::first_start: return "first_start";
        case Screen::rooms:       return "rooms";
    }
    return "home";
}

static const char* link_name(LinkStatus status)
{
    switch (status)
    {
        case LinkStatus::idle:       return "idle";
        case LinkStatus::connecting: return "connecting";
        case LinkStatus::ready:      return "ready";
        case LinkStatus::failed:     return "failed";
    }
    return "idle";
}

// --- Commands from the page -------------------------------------------------

// A command that acts on a host or a device carries the index the page read
// from its last poll AND the name it saw there (`text`): the list may have
// changed since (a host forgotten or found, a device plugged), and then the
// index points at another one. Acting only when the name still matches
// refuses a stale index (two hosts of the same name are the one case it
// can't tell apart).
static bool web_names_it(const WebCommandEntry* command, const std::string* name)
{
    if (std::strcmp(command->text, name->c_str()) != 0)
    {
        SDL_Log("Page command %d refused: its host or device changed (it saw '%s', now '%s')",
                static_cast<int32_t>(command->command), command->text, name->c_str());
        return false;
    }
    return true;
}

// What the page asked for since the last frame, through the same functions
// the app's own screens use.
void run_web_commands(App* app)
{
    WebCommandEntry command;
    while (web_commands_next(&app->web.commands, &command))
    {
        Hosts* hosts = &app->hosts;
        int32_t known = static_cast<int32_t>(hosts->known.list.size());
        bool on_pads = app->screen == Screen::gamepad || app->screen == Screen::remote_play;
        WebCommand asked = static_cast<WebCommand>(command.command);   // (a number that isn't one: no case)
        switch (asked)
        {
        case WebCommand::go:
            if (command.a >= 0 && command.a <= static_cast<int32_t>(Screen::settings) &&
                screen_offered(app, static_cast<Screen>(command.a)))
            {
                go_to(app, static_cast<Screen>(command.a));
            }
            break;
        case WebCommand::select:
            if (command.a >= 0 && command.a < known && !on_pads &&
                web_names_it(&command, &hosts->known.list[static_cast<size_t>(command.a)].name))
            {
                app->screens.home.selected = command.a;
            }
            break;
        case WebCommand::menu:
            if (command.a != 0 && on_pads && !app->overlays.menu_open)
            {
                open_menu(app);
            }
            else if (command.a == 0)
            {
                close_menu(app);
                // The page's DEVICES is a tab of its menu, so it closes with
                // it: left open it kept the pad from being sent (send_pad).
                app->overlays.devices_open = false;
            }
            break;
        case WebCommand::pair_lan:
        case WebCommand::pair_enter:
        case WebCommand::pair_cancel:
        case WebCommand::pair_done:
        case WebCommand::pair_mode:
        {
            if (app->screen != Screen::pair)
            {
                break;
            }
            int32_t found_count = hosts_listed_count(hosts);
            PairScreenPress tap = PairScreenPress::cancel;
            if (asked == WebCommand::pair_lan)
            {
                app->pair.screen.selected = command.a;   // found_count: ENTER A CODE
                tap = PairScreenPress::pair;
            }
            else if (asked == WebCommand::pair_enter)
            {
                // The page's field: ENTER A CODE right away (no list in a browser).
                if (hosts->pair.try_.step == NetPairStep::list)
                {
                    app->pair.screen.selected = found_count;
                    pair_tap(app, PairScreenPress::pair, found_count);
                }
                std::snprintf(app->pair.screen.typed, sizeof(app->pair.screen.typed), "%.9s", command.text);
                tap = PairScreenPress::submit;
            }
            else if (asked == WebCommand::pair_done)
            {
                tap = PairScreenPress::done;
            }
            else if (asked == WebCommand::pair_mode)
            {
                app->pair.screen.mode = command.a == 1 ? PairMode::code : PairMode::device;
                tap = PairScreenPress::mode;
            }
            handle_action(app, pair_tap(app, tap, found_count));
            break;
        }
        case WebCommand::forget:
            if (command.a >= 0 && command.a < known && !on_pads &&
                web_names_it(&command, &hosts->known.list[static_cast<size_t>(command.a)].name))
            {
                forget_host(app, command.a);
            }
            break;
        case WebCommand::measure:
            if (command.a >= 0 && command.a < known &&
                web_names_it(&command, &hosts->known.list[static_cast<size_t>(command.a)].name))
            {
                hosts_measure(hosts, command.a);
            }
            break;
        case WebCommand::set_name:
        {
            // As SETTINGS takes it: capitals (piccolo shows names that way),
            // at most the typed names' characters (the page's field keeps to
            // it too: settings.name_max).
            char* name = app->settings.phone_name;
            net_device_name_cut_typed(command.text);
            piccoletto_settings_set_name(&app->settings, command.text);   // cut to the field, between characters
            for (char* c = name; *c != '\0'; c++)
            {
                *c = static_cast<char>(SDL_toupper(static_cast<unsigned char>(*c)));
            }
            save_settings(app);
            hosts_set_name(hosts, name);
            break;
        }
        case WebCommand::set_user_name:
            if (command.a == 1)
            {
                net_device_name_cut_typed(command.text);
                hosts_set_user_name(hosts, command.text);   // not kept: the guest's card says nothing is saved
                break;
            }
            piccoletto_settings_set_user_name(&app->settings, command.text);
            save_settings(app);
            hosts_set_user_name(hosts, app->settings.user_name);
            break;
        case WebCommand::set_theme:
            if (command.a >= 0 && command.a < static_cast<int32_t>(RetroUiTheme::count))
            {
                piccoletto_theme_pick(&app->settings, static_cast<RetroUiTheme>(command.a));
                save_settings(app);
            }
            break;
        case WebCommand::first_start_done:
            // The page's card (its name and theme came first, as their own commands).
            app->settings.first_start_done = true;
            app->screens.first_start_pending = false;
            save_settings(app);
            break;
        case WebCommand::set_shader:
            if (command.a >= 0 && command.a < shader_preset_count(app->settings.shader_gl))
            {
                app->settings.shader = command.a;
                save_settings(app);
            }
            break;
        case WebCommand::set_pacing:
            if (command.a >= 0 && command.a < static_cast<int32_t>(StreamPacing::count))
            {
                app->settings.pacing = static_cast<StreamPacing>(command.a);
                save_settings(app);
            }
            break;
        case WebCommand::set_scaling:
            if (command.a >= 0 && command.a < static_cast<int32_t>(PICTURE_SCALING_COUNT))
            {
                app->settings.scaling = static_cast<uint32_t>(command.a);
                save_settings(app);
            }
            break;
        case WebCommand::set_max_offscreen:
            app->settings.max_offscreen = piccoletto_settings_step_offscreen(static_cast<double>(command.a) * 0.5, 0);
            save_settings(app);
            break;
        case WebCommand::set_filter:
            if (command.a >= 0 && command.a < static_cast<int32_t>(PICTURE_FILTER_COUNT))
            {
                app->settings.filter = static_cast<uint32_t>(command.a);
                save_settings(app);
            }
            break;
        case WebCommand::set_color_profile:
            if (command.a >= 0 && command.a < static_cast<int32_t>(PICTURE_COLOR_PROFILE_COUNT))
            {
                app->settings.color_profile = static_cast<uint32_t>(command.a);
                save_settings(app);
            }
            break;
        case WebCommand::set_vibrate:
            app->settings.vibrate = command.a != 0;
            save_settings(app);
            break;
        case WebCommand::bad_link_ok:
            app->screens.bad_link = false;
            break;
        case WebCommand::set_stats:
            piccoletto_settings_set_statistics(&app->settings, static_cast<uint32_t>(command.a));   // (an unknown level is OFF)
            save_settings(app);
            break;
        case WebCommand::headless:
            handle_action(app, command.a != 0 ? NavRequest::go_headless : NavRequest::play_on_host);
            break;
        case WebCommand::pause:
            handle_action(app, NavRequest::pause);
            break;
        case WebCommand::devices:
            app->overlays.devices_open = command.a != 0 && on_pads && selected_full_access(app);
            if (app->overlays.devices_open)
            {
                hosts_request_devices(hosts);
            }
            break;
        case WebCommand::move_device:
            if (command.a >= 0 && command.a < static_cast<int32_t>(hosts->ports.devices.size()) && command.b >= -1 &&
                command.b < 8 && selected_full_access(app) &&
                web_names_it(&command, &hosts->ports.devices[static_cast<size_t>(command.a)].name))
            {
                hosts_move_device(hosts, &hosts->ports.devices[static_cast<size_t>(command.a)], static_cast<int8_t>(command.b));
            }
            break;
        case WebCommand::shader_answer:
            if (app->shaders.check.state == ShaderCheckState::asking)
            {
                shader_check_answer(app, command.a != 0 ? ShaderCheckChoice::keep : ShaderCheckChoice::revert);
            }
            break;
        case WebCommand::open_link:
            open_link(app, command.text);
            break;
        }
    }
}

// --- State for the page -----------------------------------------------------

// The app's state for the page, once a frame, written into a fixed buffer.
void publish_web_state(App* app)
{
    WebDocument* web = &app->web.state;
    Hosts* hosts = &app->hosts;
    web_document_begin(web);
    web_document_string(web, "version", PICCOLETTO_VERSION);
    web_document_string(web, "screen", screen_name(app->screen));
    web_document_bool(web, "menu", app->overlays.menu_open);
    web_document_bool(web, "devices_open", app->overlays.devices_open);
    web_document_bool(web, "network", hosts->ok);
    web_document_bool(web, "lan", hosts->lan);
    web_document_int(web, "selected", guest_mode(app) ? -1 : app->screens.home.selected);

    web_document_open(web, "hosts", '[');
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        const KnownHost* host = &hosts->known.list[i];
        web_document_open(web, nullptr, '{');
        web_document_string(web, "name", host->name.c_str());
        web_document_bool(web, "online", host->online);
        web_document_bool(web, "internet", !host->online && hosts_over_internet(hosts, host));
        web_document_bool(web, "reconnecting", host->reconnecting);
        web_document_string(web, "kind", net_app_kind_label(host->kind));
        web_document_bool(web, "gamepad", (host->granted & NET_CAP_GAMEPAD) != 0);
        web_document_bool(web, "remote_play", (host->granted & NET_CAP_STREAM) != 0);
        web_document_bool(web, "full", (host->granted & NET_CAP_SETTINGS) != 0);
        web_document_int(web, "down_kbps", host->down_kbps);
        web_document_int(web, "up_kbps", host->up_kbps);
        web_document_bool(web, "measuring", hosts_measuring(hosts, static_cast<int32_t>(i)));
        web_document_close(web, '}');
    }
    web_document_close(web, ']');

    // PAIR's logic runs here while it's open (its screen isn't drawn).
    web_document_open(web, "pair", '{');
    web_document_bool(web, "paired_unreadable", app->hosts.trust_unreadable);   // n14
    if (app->screen == Screen::pair)
    {
        PairLists lists;
        PairScreenState view;
        pair_view(app, &view, &lists);
        // (NetPairStep's order; checking is the page's typing, with `checking`.)
        static const char* const STEPS[4] = {"list", "typing", "typing", "done"};
        static const char* const CODE_STEPS[3] = {"starting", "showing", "done"};
        web_document_string(web, "mode", app->pair.screen.mode == PairMode::code ? "code" : "device");
        web_document_string(web, "step", STEPS[static_cast<int32_t>(view.step)]);
        web_document_string(web, "code_step", CODE_STEPS[static_cast<int32_t>(view.code_step)]);
        // (The page has no card: a failed try's words are its error line while the card would show.)
        const char* error = view.error;
        if (error[0] == '\0')
        {
            error = view.notice_text[0] != '\0' ? view.notice_text : view.notice_title;
        }
        web_document_string(web, "error", error);
        web_document_string(web, "host", view.host_name);
        web_document_bool(web, "internet", hosts->pair.try_.internet);
        web_document_bool(web, "code_ready", view.code_ready);
        web_document_bool(web, "checking", view.checking);
        web_document_bool(web, "wrong", view.wrong);
        web_document_string(web, "code", view.shown_code);
        web_document_string(web, "done_name", view.done_name);
        web_document_string(web, "done_kind", view.done_kind);
        web_document_string(web, "done_granted", view.done_granted);
        web_document_open(web, "found", '[');
        for (int32_t i = 0; i < lists.count; i++)
        {
            web_document_open(web, nullptr, '{');
            web_document_string(web, "name", lists.names[i]);
            web_document_string(web, "kind", lists.kinds[i]);
            web_document_bool(web, "paired", lists.paired[i]);
            web_document_close(web, '}');
        }
        web_document_close(web, ']');
    }
    web_document_close(web, '}');

    PadLink link = current_link(app);
    web_document_open(web, "link", '{');
    web_document_string(web, "state", link_name(hosts->link.status));
    web_document_string(web, "host", selected_host(app));
    // The words in piccoletto's language: the page shows what it gets.
    web_document_string(web, "refusal",
                     hosts->link.status == LinkStatus::failed ? piccoletto_text(&app->strings, hosts_failure_text(hosts)) : "");
    web_document_int(web, "ping_ms", link.ping_ms);
    web_document_number(web, "loss", static_cast<double>(link.loss));
    // The port from 0, -1 = none, as guest.port below (hosts_pad_port counts
    // from 1 with 0 = none, for the LEDs): the page adds 1 to show it.
    web_document_int(web, "port", hosts_pad_port(hosts) - 1);
    web_document_bool(web, "streaming", link.streaming);
    web_document_int(web, "fps", link.fps);
    web_document_int(web, "kbps", link.kbps);
    web_document_int(web, "lost", link.lost);
    web_document_int(web, "audio_gaps", link.audio_gaps);
    web_document_int(web, "delay_ms", link.delay_ms);
    // STATS (stream_stats.h): this side's decoding and dropped frames, the
    // host's last second (host_known false from an older piccolo), and which
    // side holds the stream back (none, host, network; "" when not known).
    web_document_int(web, "decode_us", link.decode_us);
    web_document_int(web, "not_shown", link.not_shown);
    web_document_string(web, "renderer", app_renderer_name(app));
    // The whole latency (stream_latency.h; 0: not known) and its graph, as
    // multitap_hud_graph takes it.
    web_document_number(web, "latency_ms", static_cast<double>(link.latency_ms));
    web_document_open(web, "latency_columns", '[');
    bool graph = link.latency_ms > 0.0f && app->settings.statistics == STATISTICS_TIMING;
    for (uint32_t i = 0; graph && i < STATS_HUD_COLUMNS; i++)
    {
        StatsHudTone tone = stats_hud_graph_tone(link.latency_columns[i], link.latency_ms);
        web_document_open(web, nullptr, '{');
        web_document_int(web, "height", static_cast<int32_t>(100.0f * stats_hud_graph_height(link.latency_columns[i], link.latency_ms) + 0.5f));
        web_document_int(web, "tone", tone == StatsHudTone::bad ? 2 : (tone == StatsHudTone::worse ? 1 : 0));
        web_document_close(web, '}');
    }
    web_document_close(web, ']');
    web_document_bool(web, "host_known", link.host_known);
    web_document_number(web, "host_game_fps", link.host_game_fps_100 / 100.0);
    web_document_number(web, "host_sent_fps", link.host_sent_fps_100 / 100.0);
    web_document_int(web, "host_code_us", link.host_code_us);
    web_document_int(web, "host_skipped", link.host_skipped);
    web_document_int(web, "host_pending", link.host_pending);
    {
        static const char* const LIMITS[] = {"", "none", "host", "network"};
        double game_fps = app->stream.view.has_picture ? app->stream.view.info.fps : 0.0;
        web_document_string(web, "limit", LIMITS[static_cast<int32_t>(stream_stats_limit(&link, game_fps))]);
    }
    web_document_bool(web, "picture", app->stream.view.has_picture);
    web_document_string(web, "status", app->stream.shape.status);
    web_document_number(web, "aspect", static_cast<double>(app->stream.shape.aspect));
    web_document_int(web, "game_running", hosts_game_running(hosts));
    web_document_bool(web, "remote_play", selected_allows(app, NET_CAP_STREAM));
    web_document_bool(web, "watch_only", watch_only(app));
    web_document_bool(web, "full", selected_full_access(app));
    web_document_bool(web, "headless_on", hosts->stream.headless_on);
    web_document_bool(web, "headless_yours", hosts->stream.headless_yours);
    uint32_t causes = 0;
    web_document_bool(web, "pause_offered", hosts_pause(hosts, &causes));
    web_document_bool(web, "paused", (causes & NET_PAUSE_USER) != 0);
    web_document_close(web, '}');

    web_document_open(web, "guest", '{');
    web_document_bool(web, "on", guest_mode(app));
    web_document_bool(web, "play", hosts->guest.level == NetGuestLevel::play);
    web_document_int(web, "port", hosts->guest.port == NET_GUEST_NO_PORT ? -1 : static_cast<int32_t>(hosts->guest.port));
    web_document_bool(web, "full", hosts->link.refusal == NetClientRefusal::guest_full);
    web_document_bool(web, "kicked", hosts->link.status == LinkStatus::failed && hosts->link.refusal == NetClientRefusal::guest_kicked);
    // A public room: its host's user is asked to accept this browser.
    uint32_t asking_left = 0;
    web_document_bool(web, "asking", guest_mode(app) && hosts_guest_asking(hosts, static_cast<double>(SDL_GetTicks()) / 1000.0, &asking_left));
    web_document_int(web, "asking_left", asking_left);
    web_document_string(web, "host", hosts->guest.is_public ? hosts->guest.host.name.c_str() : "");   // the public list's name for it
    web_document_close(web, '}');

    web_document_open(web, "devices", '{');
    web_document_bool(web, "known", hosts->ports.devices_known);
    web_document_open(web, "list", '[');
    for (size_t i = 0; i < hosts->ports.devices.size(); i++)
    {
        const NetDevice* device = &hosts->ports.devices[i];
        static const char* const KINDS[] = {"gamepad", "keyboard", "mouse", "network"};
        static const char* const OWNERS[] = {"host", "other", "yours"};
        web_document_open(web, nullptr, '{');
        web_document_string(web, "name", device->name.c_str());
        web_document_string(web, "kind", static_cast<uint8_t>(device->kind) < 4 ? KINDS[static_cast<uint8_t>(device->kind)] : "gamepad");
        web_document_string(web, "owner", static_cast<uint8_t>(device->owner) < 3 ? OWNERS[static_cast<uint8_t>(device->owner)] : "host");
        web_document_int(web, "ports", device->ports);
        web_document_close(web, '}');
    }
    web_document_close(web, ']');
    web_document_close(web, '}');

    const PiccolettoSettings* settings = &app->settings;
    web_document_open(web, "settings", '{');
    web_document_string(web, "name", settings->phone_name);
    web_document_int(web, "name_max", static_cast<int64_t>(NET_DEVICE_NAME_TYPED_MAX));   // characters, as the app's fields
    web_document_string(web, "user_name", hosts->stream.user_name);   // the one in use (a guest's too)
    web_document_bool(web, "first_start", app->screens.first_start_pending);   // the page's first start card
    web_document_bool(web, "bad_link", app->screens.bad_link);   // a guest link that doesn't check out: its card until OK
    web_document_int(web, "theme", static_cast<int32_t>(settings->theme));
    // The themes by key, in RetroUiTheme's order (the page names them in its
    // own sentence case and sorts them, "(HD)" after an HD one's).
    web_document_open(web, "themes", '[');
    for (int32_t i = 0; i < static_cast<int32_t>(RetroUiTheme::count); i++)
    {
        RetroUiTheme theme = static_cast<RetroUiTheme>(i);
        web_document_open(web, nullptr, '{');
        web_document_string(web, "key", retro_ui_theme_key(theme));
        web_document_bool(web, "hd", retro_ui_theme_palette(theme)->hd_font);
        web_document_close(web, '}');
    }
    web_document_close(web, ']');
    // The picked theme's colors, as the page's CSS variables (site.css's
    // names), so the page's own screens wear the theme the app draws with.
    RetroUiPalette palette = piccoletto_theme_palette(settings);
    struct CssColor
    {
        const char* name;
        uint32_t    argb;
    };
    const CssColor CSS_COLORS[] = {
        {"bg", palette.background},         {"band", palette.panel_face},
        {"card", palette.panel_face},       {"card-on-band", palette.background},
        {"text", palette.text},             {"muted", palette.text_disabled},
        {"shadow", palette.panel_dark},     {"edge", palette.button_light},
        {"grid", palette.field_face},       {"accent", palette.highlight},
        {"on-accent", palette.text_highlight}, {"heading-accent", palette.highlight},
        {"link", palette.section},          {"good", palette.check},
        {"code-bg", palette.field_face},
    };
    web_document_open(web, "colors", '{');
    for (const CssColor& color : CSS_COLORS)
    {
        char hex[8];
        std::snprintf(hex, sizeof(hex), "#%06X", static_cast<unsigned>(color.argb & 0xFFFFFFu));
        web_document_string(web, color.name, hex);
    }
    web_document_close(web, '}');
    web_document_bool(web, "vibrate", settings->vibrate);
    web_document_int(web, "statistics", settings->statistics);
    web_document_int(web, "statistics_shown", settings->statistics_shown);   // the level the HUD's square brings back
    web_document_int(web, "pacing", static_cast<int32_t>(settings->pacing));
    web_document_int(web, "shader", settings->shader);
    // The picture: indices into picture_settings.h's lists (the page has
    // their names in its own case), MAX OFFSCREEN in percent.
    web_document_int(web, "scaling", settings->scaling);
    web_document_number(web, "max_offscreen", settings->max_offscreen);
    web_document_int(web, "filter", settings->filter);
    web_document_int(web, "color_profile", settings->color_profile);
    web_document_open(web, "shaders", '[');
    for (int32_t i = 0; i < shader_preset_count(settings->shader_gl); i++)
    {
        web_document_string(web, nullptr, piccoletto_shader_label(&app->strings, settings->shader_gl, i));
    }
    web_document_close(web, ']');
    web_document_close(web, '}');

    bool asking = app->shaders.check.state == ShaderCheckState::asking;
    web_document_open(web, "shader_check", '{');
    web_document_bool(web, "asking", asking);
    web_document_string(web, "name", asking ? piccoletto_shader_label(&app->strings, settings->shader_gl, settings->shader) : "");
    web_document_number(web, "fps", asking && app->shaders.check.measured_ns > 0.0 ? 1e9 / app->shaders.check.measured_ns : 0.0);
    web_document_number(web, "target", display_hz(app));
    web_document_close(web, '}');
    if (!web_document_end(web))
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "web shell: the state didn't fit (%zu bytes)", web->size);
    }
}
