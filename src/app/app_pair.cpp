// PAIR's glue: what its screen shows (from hosts.pair's try and hosts.code's offer), what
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

// hosts_update's clock (SDL_GetTicks in seconds): a try's press and its time-out.
static double now_seconds()
{
    return static_cast<double>(SDL_GetTicks()) / 1000.0;
}

// Once a frame while PAIR is open, on every UI (app_frame): what the try did
// since (hosts_update fed it the network's events), and the screen drops what
// a failed try or a wrong code leave behind.
void pair_update(App* app)
{
    // The list may have changed since it was drawn: the selection stays on
    // what was picked, not on its old row.
    app->pair.screen.selected = pairing_pick_row(&app->hosts, &app->pair.pairing.pick);
    PairingFollowed followed = pairing_follow(&app->hosts);
    if (followed == PairingFollowed::failed)
    {
        pair_screen_reset(&app->pair.screen);
        // The card says it for a moment (the list is back under it):
        // PAIRING TIMED OUT, or PAIRING FAILED and, refused, why.
        NetPairNotice notice = app->hosts.pair.try_.notice;
        app->pair.notice_ms = SDL_GetTicks() > 0 ? SDL_GetTicks() : 1;
        app->pair.notice_title = notice == NetPairNotice::timed_out ? Str::net_pair_timed_out : Str::net_pair_failed;
        app->pair.notice_reason = notice == NetPairNotice::refused ? hosts_pair_notice_text(&app->hosts) : HOSTS_NO_TEXT;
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
    const NetPairTry* attempt = &hosts->pair.try_;
    *view = PairScreenState{};
    view->strings = strings;
    view->step = attempt->step;
    view->found = lists->names;
    view->found_kinds = lists->kinds;
    view->found_paired = lists->paired;
    view->found_count = lists->count;
    view->busy_device = attempt->step == NetPairStep::typing || attempt->step == NetPairStep::checking;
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
    view->host_name = attempt->host.name;   // the row's, then what it says ("" = THE OTHER DEVICE)
    // On this network the device pops its code up first; ENTER A CODE types
    // first (and again after a wrong one).
    view->code_ready = attempt->step == NetPairStep::typing &&
                       (attempt->code_asked || (attempt->internet && !attempt->connection_started));
    view->checking = attempt->step == NetPairStep::checking;
    view->wrong = attempt->step == NetPairStep::typing && attempt->wrong;
    int32_t paired = pairing_host_index(hosts);
    if (paired >= 0)
    {
        const KnownHost* host = &hosts->known.list[static_cast<size_t>(paired)];
        caps_label(strings, host->granted, &app->pair.granted);
        view->done_name = host->name.c_str();
        view->done_kind = net_app_kind_label(host->kind);
        view->done_granted = app->pair.granted.c_str();
    }
    // GENERATE PAIRING CODE: PAIRED WITH at once once a device typed it, what
    // it lets this phone use NOT KNOWN YET until it says (piccolo's way, N9).
    // A piccolo's request (it picked this phone in its PAIR A DEVICE): its
    // code, on the same screen as a shown one.
    const NetPairOffer* offer = &hosts->code.offer;
    view->busy_code = offer->shown || offer->request;
    if (offer->done)
    {
        view->code_step = PairCodeStep::done;
        if (offer->done_there_known)
        {
            caps_label(strings, offer->done_there, &app->pair.granted);
        }
        else
        {
            app->pair.granted = piccoletto_text(strings, Str::caps_not_known);
        }
        view->done_name = offer->done_info.name;
        view->done_kind = net_app_kind_label(offer->done_info.kind);
        view->done_granted = app->pair.granted.c_str();
    }
    else if (offer->request)
    {
        view->code_step = PairCodeStep::showing;
        view->shown_code = offer->request_code;
    }
    else if (offer->shown)
    {
        view->code_step = PairCodeStep::showing;
        view->shown_code = offer->shown_code;
    }
    else
    {
        view->code_step = PairCodeStep::starting;
    }
    // Why the code went (TRY AGAIN shows another), or a device that gave up
    // on it while it stays; NETWORK ERROR when it couldn't be shown.
    if (hosts->ok && app->pair.screen.mode == PairMode::code && !offer->done)
    {
        view->error = hosts->code.failed ? piccoletto_text(strings, Str::pair_network_error)
                                         : piccoletto_text(strings, pairing_code_notice_text(hosts));
    }
}

// --- PAIR's taps ------------------------------------------------------------

// PAIR A DEVICE back to its list.
static void pair_device_reset(App* app)
{
    pairing_back_to_list(&app->hosts);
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
            hosts_show_code(hosts, app->pair.pairing.beacon.c_str(), now_seconds());
            tell_identity_unreadable(app);
        }
        else
        {
            pairing_end_shown(hosts);
        }
        break;
    case PairScreenPress::pair:
        // (The start clears the last try's notice; a connection that can't
        // start ends it at once, and its card shows next frame.)
        app->pair.notice_ms = 0;   // the last try's card goes
        std::memset(app->pair.screen.typed, 0, sizeof(app->pair.screen.typed));
        if (app->pair.screen.selected >= 0 && app->pair.screen.selected < found_count)
        {
            pairing_start_with_device(hosts, hosts_listed(hosts, app->pair.screen.selected), now_seconds());
        }
        else if (app->pair.screen.selected == found_count)
        {
            pairing_start_with_code(hosts, now_seconds());
        }
        break;
    case PairScreenPress::submit:
        pairing_submit_code(hosts, app->pair.screen.typed, app->pair.pairing.beacon.c_str());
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
        send_code(&app->strings, hosts->code.offer.request ? hosts->code.offer.request_code : hosts->code.offer.shown_code);
        break;
    case PairScreenPress::retry:
        // TRY AGAIN: networking first if it isn't running, then (GENERATE
        // PAIRING CODE) a new code.
        networking_start(app);
        if (hosts->ok && app->pair.screen.mode == PairMode::code)
        {
            hosts_show_code(hosts, app->pair.pairing.beacon.c_str(), now_seconds());
        }
        tell_identity_unreadable(app);
        break;
    case PairScreenPress::done:
    {
        int32_t index = pairing_host_index(hosts);
        if (app->pair.screen.mode == PairMode::code)
        {
            // The device that typed our code, by its key (the list may have moved).
            index = pairing_code_host_index(hosts);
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
        view->step = NetPairStep::typing;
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
        view->step = NetPairStep::done;
        view->done_name = "KITCHEN PC";
        view->done_kind = "PICCOLO";
        caps_label(strings, NET_CAP_GAMEPAD | NET_CAP_STREAM | NET_CAP_SETTINGS, &app->pair.granted);
        view->done_granted = app->pair.granted.c_str();
        break;
    case 4:
        app->pair.screen.mode = PairMode::device;
        view->step = NetPairStep::list;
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
        view->step = NetPairStep::list;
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
