// PAIR's glue: what its screen shows (from hosts.pair and hosts.code), what
// its taps do, the example steps for testing, SEND CODE.

#include "app_pair.h"
#include "app.h"

#include "platform.h"

// --- Words for a device -----------------------------------------------------

// PICCOLO / PICCOLETTO / PICCOLINO: a device's kind, as the screens show it.
const char* kind_label(NetAppKind kind)
{
    switch (kind)
    {
    case NetAppKind::piccolo:
        return "PICCOLO";
    case NetAppKind::piccoletto:
        return "PICCOLETTO";
    case NetAppKind::piccolino:
        return "PICCOLINO";
    }
    return "PICCOLO";
}

// "GAMEPAD, REMOTE PLAY" (the labels on the pairing page), or "-".
static void caps_label(NetCaps caps, std::string* out)
{
    static const char* const NAMES[NET_CAP_COUNT] = {"GAMEPAD", "REMOTE PLAY", "SETTINGS", "FILE TRANSFER"};
    out->clear();
    for (uint32_t i = 0; i < NET_CAP_COUNT; i++)
    {
        if ((caps & (1u << i)) != 0)
        {
            *out += out->empty() ? "" : ", ";
            *out += NAMES[i];
        }
    }
    if (out->empty())
    {
        *out = "-";
    }
}

// --- SEND CODE --------------------------------------------------------------

// SEND CODE: the code to whoever sits at the piccolo. Android: its share
// sheet (PiccolettoActivity.shareText); elsewhere the clipboard.
static void send_code(const char* code)
{
    char text[160];
    std::snprintf(text, sizeof(text),
                  "PICCOLETTO PAIRING CODE: %.3s %.3s %.3s. TYPE IT ON THE PICCOLO IN PAIR... > PAIR A DEVICE > ENTER A CODE.",
                  code, code + 3, code + 6);
    platform_share_text(text);
}

// --- PAIR's view ------------------------------------------------------------

void pair_view(App* app, PairView* view, PairLists* lists)
{
    Hosts* hosts = &app->hosts;
    lists->count = hosts_unpaired_count(hosts);
    for (int32_t i = 0; i < lists->count; i++)
    {
        const FoundHost* found = hosts_unpaired(hosts, i);
        lists->names[i] = found->name;
        lists->kinds[i] = kind_label(found->kind);
    }
    // PAIR A DEVICE's step.
    if (hosts->pair == PairStatus::paired)
    {
        app->pairing.step = PairStep::done;
        app->pairing.host = hosts->paired_index;
        hosts->pair = PairStatus::idle;
    }
    if (hosts->pair == PairStatus::failed && app->pairing.last != PairStatus::failed)
    {
        // Back to the list, saying why (a new try starts over).
        app->pairing.step = PairStep::list;
        app->pairing.entered = false;
        pair_screen_reset(&app->pairing.screen);
    }
    app->pairing.last = hosts->pair;
    // A wrong code: the device shows a new one, typed again.
    if (hosts->pair_code_needed && app->pairing.entered)
    {
        app->pairing.entered = false;
        std::memset(app->pairing.screen.typed, 0, sizeof(app->pairing.screen.typed));
    }
    if (hosts->pair_code_needed && hosts->pair_host.name[0] != '\0')
    {
        app->pairing.name = hosts->pair_host.name;   // ENTER A CODE: now we know who
    }

    *view = PairView{};
    view->step = app->pairing.step;
    view->found = lists->names;
    view->found_kinds = lists->kinds;
    view->found_count = lists->count;
    view->busy_device = app->pairing.step == PairStep::typing;
    view->busy_code = hosts->code == CodeStatus::showing || hosts->code == CodeStatus::chosen;
    if (!hosts->ok)
    {
        view->error = "NO NETWORK";
    }
    else if (hosts->pair == PairStatus::failed)
    {
        view->error = hosts_pair_failure_text(hosts);
    }
    view->host_name = app->pairing.name.c_str();
    // On this network the device pops its code up first; ENTER A CODE types
    // first (and again after a wrong one).
    view->code_ready = hosts->pair_code_needed || (app->pairing.internet && hosts->pair != PairStatus::busy);
    view->checking = app->pairing.entered && hosts->pair == PairStatus::busy && !hosts->pair_code_needed;
    view->wrong = hosts->pair_code_needed && hosts->pair_retry;
    if (app->pairing.step == PairStep::done && app->pairing.host >= 0 &&
        app->pairing.host < static_cast<int32_t>(hosts->known.size()))
    {
        const KnownHost* host = &hosts->known[static_cast<size_t>(app->pairing.host)];
        caps_label(host->granted, &app->pairing.granted);
        view->done_name = host->name.c_str();
        view->done_kind = kind_label(host->kind);
        view->done_granted = app->pairing.granted.c_str();
    }
    // GENERATE PAIRING CODE.
    switch (hosts->code)
    {
    case CodeStatus::idle:
        view->code_step = PairCodeStep::starting;
        break;
    case CodeStatus::failed:
        view->code_step = PairCodeStep::starting;
        view->error = hosts->code_error;
        break;
    case CodeStatus::showing:
        view->code_step = PairCodeStep::showing;
        view->shown_code = hosts->code_digits;
        break;
    case CodeStatus::chosen:
    case CodeStatus::paired:
        view->code_step = hosts->code == CodeStatus::chosen ? PairCodeStep::chosen : PairCodeStep::done;
        caps_label(hosts->code_granted, &app->pairing.granted);
        view->done_name = hosts->code_host.c_str();
        view->done_kind = kind_label(hosts->code_kind);
        view->done_granted = app->pairing.granted.c_str();
        break;
    }
    if (app->pairing.screen.mode == PairMode::code && hosts->code != CodeStatus::failed && hosts->ok)
    {
        view->error = "";
    }
}

// --- PAIR's taps ------------------------------------------------------------

// PAIR A DEVICE back to its list.
static void pair_device_reset(App* app)
{
    hosts_cancel(&app->hosts);
    pair_screen_reset(&app->pairing.screen);
    app->pairing.step = PairStep::list;
    app->pairing.internet = false;
    app->pairing.entered = false;
    app->pairing.name.clear();
}

NavAction pair_tap(App* app, PairTap tap, int32_t found_count)
{
    Hosts* hosts = &app->hosts;
    switch (tap)
    {
    case PairTap::none:
        break;
    case PairTap::mode:
        // GENERATE PAIRING CODE shows a code as soon as it's picked.
        if (app->pairing.screen.mode == PairMode::code)
        {
            pair_device_reset(app);
            hosts_show_code(hosts, app->pairing.beacon.c_str());
        }
        else
        {
            hosts_end_code(hosts);
        }
        break;
    case PairTap::pair:
        hosts->pair = PairStatus::idle;
        std::memset(app->pairing.screen.typed, 0, sizeof(app->pairing.screen.typed));
        app->pairing.entered = false;
        if (app->pairing.screen.selected >= 0 && app->pairing.screen.selected < found_count)
        {
            // On this network: it pops its code up for us to type.
            const FoundHost* found = hosts_unpaired(hosts, app->pairing.screen.selected);
            app->pairing.internet = false;
            app->pairing.name = found->name;
            if (!hosts_pair(hosts, found->address))
            {
                hosts->pair = PairStatus::failed;
                hosts->refusal = NetClientRefusal::connection;
                break;
            }
            app->pairing.step = PairStep::typing;
        }
        else if (app->pairing.screen.selected == found_count)
        {
            // ENTER A CODE: the code first, then the beacon.
            app->pairing.internet = true;
            app->pairing.name.clear();
            app->pairing.step = PairStep::typing;
        }
        break;
    case PairTap::submit:
        if (!net_pair_code_valid(app->pairing.screen.typed))
        {
            break;
        }
        if (hosts->pair_code_needed)
        {
            app->pairing.entered = hosts_pair_enter(hosts, app->pairing.screen.typed);
        }
        else if (app->pairing.internet && hosts->pair != PairStatus::busy)
        {
            app->pairing.entered = hosts_pair_internet(hosts, app->pairing.screen.typed, app->pairing.beacon.c_str());
            if (!app->pairing.entered)
            {
                hosts->pair = PairStatus::failed;
                hosts->refusal = NetClientRefusal::beacon_unreachable;
            }
        }
        break;
    case PairTap::cancel:
        if (app->pairing.screen.mode == PairMode::code)
        {
            hosts_end_code(hosts);
            app->pairing.screen.mode = PairMode::device;
        }
        pair_device_reset(app);
        break;
    case PairTap::send_code:
        send_code(hosts->code_digits);
        break;
    case PairTap::retry:
        hosts_show_code(hosts, app->pairing.beacon.c_str());
        break;
    case PairTap::done:
    {
        int32_t index = app->pairing.host;
        if (app->pairing.screen.mode == PairMode::code)
        {
            // The device that typed our code, by its key (the list may have moved).
            for (size_t i = 0; i < hosts->known.size(); i++)
            {
                if (std::memcmp(hosts->known[i].key, hosts->code_key, NET_KEY_SIZE) == 0)
                {
                    index = static_cast<int32_t>(i);
                }
            }
            hosts_end_code(hosts);
        }
        if (index >= 0)
        {
            app->screens.home.selected = index;
        }
        return NavAction::home;
    }
    }
    return NavAction::none;
}

// --- Drawing ----------------------------------------------------------------

// For testing without devices (--screen pair-typing, pair-code, pair-paired):
// an example of that step over what pair_view found.
void pair_example(App* app, PairView* view)
{
    switch (app->pairing.example)
    {
    case 1:
        app->pairing.screen.mode = PairMode::device;
        view->step = PairStep::typing;
        view->host_name = "KITCHEN PC";
        view->code_ready = true;
        if (app->pairing.screen.typed[0] == '\0')
        {
            std::snprintf(app->pairing.screen.typed, sizeof(app->pairing.screen.typed), "%s", "482193");
        }
        break;
    case 2:
        app->pairing.screen.mode = PairMode::code;
        view->code_step = PairCodeStep::showing;
        view->shown_code = "915004238";
        view->busy_code = true;
        view->error = "";
        break;
    case 3:
        app->pairing.screen.mode = PairMode::device;
        view->step = PairStep::done;
        view->done_name = "KITCHEN PC";
        view->done_kind = "PICCOLO";
        view->done_granted = "GAMEPAD, REMOTE PLAY, SETTINGS";
        break;
    default:
        break;
    }
}

NavAction draw_pair(App* app)
{
    PairLists lists;
    PairView view;
    pair_view(app, &view, &lists);
    pair_example(app, &view);
    PairTap tap = PairTap::none;
    NavAction action = pair_screen_draw(&app->pairing.screen, &app->ui, &view, &tap);
    NavAction tapped = pair_tap(app, tap, lists.count);
    return tapped != NavAction::none ? tapped : action;
}
