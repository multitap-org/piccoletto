// PAIR's glue: what its screen shows (from hosts.pair.status and hosts.code.status), what
// its taps do, the example steps for testing, SEND CODE.

#include "app_pair.h"
#include "app.h"

#include "app_hosts.h"
#include "platform.h"

#include <cstdio>
#include <cstring>
#include <string>

#include <SDL3/SDL.h>

#include "hosts.h"
#include "net_pair_link.h"
#include "pair_screen.h"
#include "pairing.h"
#include "piccoletto_text.h"

// --- Words for a device -----------------------------------------------------

// A device's kind as the screens show it is multitap-net's
// net_app_kind_label (PICCOLO, PICCOLETTO, PICCOLINO: names, the same in
// every language).

// "GAMEPAD, REMOTE PLAY" (the labels on the pairing page) in the current
// language, or "-". piccoletto's own, not multitap-net's net_caps_label: that
// one is English only, and these words are translated (as piccolo's).
void pair_caps_text(const Localization* strings, NetCaps caps, char* out, size_t capacity)
{
    static const Str NAMES[NET_CAP_COUNT] = {Str::cap_gamepad, Str::cap_remote_play, Str::cap_settings, Str::cap_file_transfer};
    size_t used = 0;
    out[0] = '\0';
    for (uint32_t i = 0; i < NET_CAP_COUNT; i++)
    {
        if ((caps & (1u << i)) == 0 || used >= capacity)
        {
            continue;
        }
        int written = std::snprintf(out + used, capacity - used, "%s%s", used > 0 ? ", " : "", piccoletto_text(strings, NAMES[i]));
        used += written > 0 ? static_cast<size_t>(written) : 0;
    }
    if (out[0] == '\0')
    {
        std::snprintf(out, capacity, "%s", "-");
    }
}

static void caps_label(const Localization* strings, NetCaps caps, std::string* out)
{
    char text[CAPS_TEXT_MAX];
    pair_caps_text(strings, caps, text, sizeof(text));
    *out = text;
}

// --- SEND CODE --------------------------------------------------------------

// SEND CODE: the code to whoever sits at the piccolo. Android: its share
// sheet (PiccolettoActivity.shareText); elsewhere the clipboard.
static void send_code(const Localization* strings, const char* code)
{
    char text[256];
    std::snprintf(text, sizeof(text), piccoletto_text(strings, Str::pair_share_text), code, code + 3, code + 6);
    platform_share_text(text);
}

// --- Following the pairing --------------------------------------------------

// Once a frame while PAIR is open, on every UI (app_frame): the pairing takes
// what the network reported, and the screen drops what a failed try or a
// wrong code leave behind.
void pair_update(App* app)
{
    // The list may have changed since it was drawn: the selection stays on
    // what was picked, not on its old row.
    app->pair.screen.selected = pairing_pick_row(&app->hosts, &app->pair.pairing.pick);
    double now = static_cast<double>(SDL_GetTicks()) / 1000.0;   // (hosts_update's clock)
    PairingFollowed followed = pairing_follow(&app->pair.pairing, &app->hosts, now);
    if (followed == PairingFollowed::failed)
    {
        pair_screen_reset(&app->pair.screen);
        // The card says it for a moment (the list is back under it).
        app->pair.notice_ms = SDL_GetTicks() > 0 ? SDL_GetTicks() : 1;
        app->pair.notice_title = app->pair.pairing.timed_out ? Str::net_pair_timed_out : Str::net_pair_failed;
        app->pair.notice_reason = app->pair.pairing.timed_out ? HOSTS_NO_TEXT : hosts_pair_failure_text(&app->hosts);
    }
    if (followed == PairingFollowed::code_wrong)
    {
        std::memset(app->pair.screen.typed, 0, sizeof(app->pair.screen.typed));
    }
}

// --- PAIR's view ------------------------------------------------------------

// What PAIR shows now: nothing here changes the pairing.
void pair_view(App* app, PairScreenState* view, PairLists* lists)
{
    Hosts* hosts = &app->hosts;
    const Localization* strings = &app->strings;
    lists->count = hosts_listed_count(hosts);
    for (int32_t i = 0; i < lists->count; i++)
    {
        // A device already paired: PAIRED in place of its kind (piccolo's pair_paired).
        const NetFoundDevice* found = hosts_listed(hosts, i);
        lists->names[i] = found->name.c_str();
        lists->paired[i] = found->paired;
        lists->kinds[i] = found->paired ? piccoletto_text(strings, Str::pair_paired) : net_app_kind_label(found->kind);
    }
    *view = PairScreenState{};
    view->strings = strings;
    view->step = app->pair.pairing.phase;
    view->found = lists->names;
    view->found_kinds = lists->kinds;
    view->found_paired = lists->paired;
    view->found_count = lists->count;
    view->busy_device = app->pair.pairing.phase == PairDevicePhase::typing ||
                        app->pair.pairing.phase == PairDevicePhase::checking;
    view->busy_code = hosts->code.status == CodeStatus::showing || hosts->code.status == CodeStatus::chosen;
    if (!hosts->ok)
    {
        // NETWORK ERROR on both tabs, their actions greyed; TRY AGAIN starts
        // networking again (a phone's network comes back). (piccolo also has
        // ENABLE NETWORK / ENABLE INTERNET DISCOVERY there, for its own
        // settings: piccoletto has none.)
        view->no_network = true;
        view->error = piccoletto_text(strings, Str::pair_network_error);
    }
    // A failed try: its card, for a moment (no line that stays).
    if (app->pair.notice_ms != 0 && SDL_GetTicks() - app->pair.notice_ms < PAIR_NOTICE_MS)
    {
        view->notice_title = piccoletto_text(strings, app->pair.notice_title);
        view->notice_text = piccoletto_text(strings, app->pair.notice_reason);
    }
    view->host_name = app->pair.pairing.name.c_str();
    // On this network the device pops its code up first; ENTER A CODE types
    // first (and again after a wrong one).
    view->code_ready = hosts->pair.code_needed || (app->pair.pairing.internet && hosts->pair.status != PairStatus::busy);
    view->checking = app->pair.pairing.phase == PairDevicePhase::checking && hosts->pair.status == PairStatus::busy &&
                     !hosts->pair.code_needed;
    view->wrong = hosts->pair.code_needed && hosts->pair.retry;
    int32_t paired = pairing_host_index(&app->pair.pairing, hosts);
    if (app->pair.pairing.phase == PairDevicePhase::done && paired >= 0)
    {
        const KnownHost* host = &hosts->known.list[static_cast<size_t>(paired)];
        caps_label(strings, host->granted, &app->pair.granted);
        view->done_name = host->name.c_str();
        view->done_kind = net_app_kind_label(host->kind);
        view->done_granted = app->pair.granted.c_str();
    }
    // GENERATE PAIRING CODE.
    switch (hosts->code.status)
    {
    case CodeStatus::idle:
        view->code_step = PairCodeStep::starting;
        break;
    case CodeStatus::failed:
        view->code_step = PairCodeStep::starting;
        view->error = piccoletto_text(strings, hosts->code.error);
        break;
    case CodeStatus::showing:
        view->code_step = PairCodeStep::showing;
        view->shown_code = hosts->code.digits;
        view->error = piccoletto_text(strings, hosts->code.notice);   // a device that gave up on it (the code stays)
        break;
    case CodeStatus::chosen:
    case CodeStatus::paired:
        view->code_step = hosts->code.status == CodeStatus::chosen ? PairCodeStep::chosen : PairCodeStep::done;
        if (hosts->code.status == CodeStatus::paired && !hosts->code.granted_known)
        {
            app->pair.granted = piccoletto_text(strings, Str::caps_not_known);   // it paired, then never said (no DONE there)
        }
        else
        {
            caps_label(strings, hosts->code.granted, &app->pair.granted);
        }
        view->done_name = hosts->code.host.c_str();
        view->done_kind = net_app_kind_label(hosts->code.kind);
        view->done_granted = app->pair.granted.c_str();
        break;
    }
    if (app->pair.screen.mode == PairMode::code && hosts->code.status != CodeStatus::failed &&
        hosts->code.status != CodeStatus::showing && hosts->ok)
    {
        view->error = "";
    }
}

// --- PAIR's taps ------------------------------------------------------------

// PAIR A DEVICE back to its list.
static void pair_device_reset(App* app)
{
    pairing_back_to_list(&app->pair.pairing, &app->hosts);
    pair_screen_reset(&app->pair.screen);
}

NavRequest pair_tap(App* app, PairScreenPress tap, int32_t found_count)
{
    Hosts* hosts = &app->hosts;
    switch (tap)
    {
    case PairScreenPress::none:
        break;
    case PairScreenPress::mode:
        // GENERATE PAIRING CODE shows a code as soon as it's picked.
        if (app->pair.screen.mode == PairMode::code)
        {
            pair_device_reset(app);
            hosts_show_code(hosts, app->pair.pairing.beacon.c_str());
        }
        else
        {
            pairing_end_shown(hosts);
        }
        break;
    case PairScreenPress::pair:
        pairing_new_try(&app->pair.pairing, hosts);
        app->pair.notice_ms = 0;   // the last try's card goes
        std::memset(app->pair.screen.typed, 0, sizeof(app->pair.screen.typed));
        if (app->pair.screen.selected >= 0 && app->pair.screen.selected < found_count)
        {
            pairing_start_with_device(&app->pair.pairing, hosts, app->pair.screen.selected);
        }
        else if (app->pair.screen.selected == found_count)
        {
            pairing_start_with_code(&app->pair.pairing);
        }
        break;
    case PairScreenPress::submit:
        if (!net_pair_code_valid(app->pair.screen.typed))
        {
            break;
        }
        pairing_submit_code(&app->pair.pairing, hosts, app->pair.screen.typed);
        break;
    case PairScreenPress::cancel:
        if (app->pair.screen.mode == PairMode::code)
        {
            // GENERATE PAIRING CODE's CANCEL ends the code and leaves PAIR,
            // as piccolo's (leave_pair takes the code down).
            return NavRequest::home;
        }
        pair_device_reset(app);   // typing a code: back to the list
        break;
    case PairScreenPress::send_code:
        send_code(&app->strings, hosts->code.digits);
        break;
    case PairScreenPress::retry:
        // TRY AGAIN: networking first if it isn't running, then (GENERATE
        // PAIRING CODE) a new code.
        networking_start(app);
        if (hosts->ok && app->pair.screen.mode == PairMode::code)
        {
            hosts_show_code(hosts, app->pair.pairing.beacon.c_str());
        }
        break;
    case PairScreenPress::done:
    {
        int32_t index = pairing_host_index(&app->pair.pairing, hosts);
        if (app->pair.screen.mode == PairMode::code)
        {
            // The device that typed our code, by its key (the list may have moved).
            for (size_t i = 0; i < hosts->known.list.size(); i++)
            {
                if (std::memcmp(hosts->known.list[i].key, hosts->code.key, NET_KEY_SIZE) == 0)
                {
                    index = static_cast<int32_t>(i);
                }
            }
            pairing_end_shown(hosts);
        }
        if (index >= 0)
        {
            app->screens.home.selected = index;
        }
        return NavRequest::home;
    }
    }
    // What is picked now, by what it is (the next frame's list may differ).
    app->pair.pairing.pick = pairing_pick_at(hosts, app->pair.screen.selected);
    return NavRequest::none;
}

// --- Drawing ----------------------------------------------------------------

// For testing without devices (DEBUG, and --screen pair-typing, pair-code,
// pair-paired, pair-timed-out, pair-too-many, pair-not-known, pair-no-network):
// an example of that step over what pair_view found.
void pair_example(App* app, PairScreenState* view)
{
    const Localization* strings = &app->strings;
    switch (app->pair.example)
    {
    case 1:
        app->pair.screen.mode = PairMode::device;
        view->step = PairDevicePhase::typing;
        view->host_name = "KITCHEN PC";
        view->code_ready = true;
        if (app->pair.screen.typed[0] == '\0')
        {
            std::snprintf(app->pair.screen.typed, sizeof(app->pair.screen.typed), "%s", "482193");
        }
        break;
    case 2:
        app->pair.screen.mode = PairMode::code;
        view->code_step = PairCodeStep::showing;
        view->shown_code = "915004238";
        view->busy_code = true;
        view->error = "";
        break;
    case 3:
        app->pair.screen.mode = PairMode::device;
        view->step = PairDevicePhase::done;
        view->done_name = "KITCHEN PC";
        view->done_kind = "PICCOLO";
        caps_label(strings, NET_CAP_GAMEPAD | NET_CAP_STREAM | NET_CAP_SETTINGS, &app->pair.granted);
        view->done_granted = app->pair.granted.c_str();
        break;
    case 4:
        app->pair.screen.mode = PairMode::device;
        view->step = PairDevicePhase::list;
        view->notice_title = piccoletto_text(strings, Str::net_pair_timed_out);
        break;
    case 5:
        app->pair.screen.mode = PairMode::code;
        view->code_step = PairCodeStep::starting;
        view->error = piccoletto_text(strings, Str::net_refused_wrong_code);
        break;
    case 6:
        app->pair.screen.mode = PairMode::code;
        view->code_step = PairCodeStep::done;
        view->done_name = "KITCHEN PC";
        view->done_kind = "PICCOLO";
        view->done_granted = piccoletto_text(strings, Str::caps_not_known);
        break;
    case 7:
        // Both tabs as without networking (the tab can be switched).
        view->step = PairDevicePhase::list;
        view->code_step = PairCodeStep::starting;
        view->no_network = true;
        view->error = piccoletto_text(strings, Str::pair_network_error);
        break;
    default:
        break;
    }
}

// Draws PAIR; *tap is what was tapped (pair_tap does it, after the frame)
// and *found_count the list's length it was tapped in.
NavRequest draw_pair(App* app, PairScreenPress* tap, int32_t* found_count)
{
    PairLists lists;
    PairScreenState view;
    pair_view(app, &view, &lists);
    pair_example(app, &view);
    *found_count = lists.count;
    return pair_screen_draw(&app->pair.screen, &app->ui, &view, tap);
}
