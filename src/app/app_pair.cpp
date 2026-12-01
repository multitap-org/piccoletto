// PAIR's glue: what its screen shows (from hosts.pair.status and hosts.code.status), what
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

// --- Following the pairing --------------------------------------------------

// Once a frame while PAIR is open, on every UI (app_frame): the pairing takes
// what the network reported, and the screen drops what a failed try or a
// wrong code leave behind.
void pair_update(App* app)
{
    // The list may have changed since it was drawn: the selection stays on
    // what was picked, not on its old row.
    app->pair.screen.selected = pairing_pick_row(&app->hosts, &app->pair.pairing.pick);
    PairingFollowed followed = pairing_follow(&app->pair.pairing, &app->hosts);
    if (followed.back_to_list)
    {
        pair_screen_reset(&app->pair.screen);
    }
    if (followed.type_again)
    {
        std::memset(app->pair.screen.typed, 0, sizeof(app->pair.screen.typed));
    }
}

// --- PAIR's view ------------------------------------------------------------

// What PAIR shows now: nothing here changes the pairing.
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
    *view = PairView{};
    view->step = app->pair.pairing.step;
    view->found = lists->names;
    view->found_kinds = lists->kinds;
    view->found_count = lists->count;
    view->busy_device = app->pair.pairing.step == PairStep::typing;
    view->busy_code = hosts->code.status == CodeStatus::showing || hosts->code.status == CodeStatus::chosen;
    if (!hosts->ok)
    {
        view->error = "NO NETWORK";
    }
    else if (hosts->pair.status == PairStatus::failed)
    {
        view->error = hosts_pair_failure_text(hosts);
    }
    view->host_name = app->pair.pairing.name.c_str();
    // On this network the device pops its code up first; ENTER A CODE types
    // first (and again after a wrong one).
    view->code_ready = hosts->pair.code_needed || (app->pair.pairing.internet && hosts->pair.status != PairStatus::busy);
    view->checking = app->pair.pairing.entered && hosts->pair.status == PairStatus::busy && !hosts->pair.code_needed;
    view->wrong = hosts->pair.code_needed && hosts->pair.retry;
    int32_t paired = pairing_host_index(&app->pair.pairing, hosts);
    if (app->pair.pairing.step == PairStep::done && paired >= 0)
    {
        const KnownHost* host = &hosts->known.list[static_cast<size_t>(paired)];
        caps_label(host->granted, &app->pair.granted);
        view->done_name = host->name.c_str();
        view->done_kind = kind_label(host->kind);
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
        view->error = hosts->code.error;
        break;
    case CodeStatus::showing:
        view->code_step = PairCodeStep::showing;
        view->shown_code = hosts->code.digits;
        break;
    case CodeStatus::chosen:
    case CodeStatus::paired:
        view->code_step = hosts->code.status == CodeStatus::chosen ? PairCodeStep::chosen : PairCodeStep::done;
        caps_label(hosts->code.granted, &app->pair.granted);
        view->done_name = hosts->code.host.c_str();
        view->done_kind = kind_label(hosts->code.kind);
        view->done_granted = app->pair.granted.c_str();
        break;
    }
    if (app->pair.screen.mode == PairMode::code && hosts->code.status != CodeStatus::failed && hosts->ok)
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

NavAction pair_tap(App* app, PairTap tap, int32_t found_count)
{
    Hosts* hosts = &app->hosts;
    switch (tap)
    {
    case PairTap::none:
        break;
    case PairTap::mode:
        // GENERATE PAIRING CODE shows a code as soon as it's picked.
        if (app->pair.screen.mode == PairMode::code)
        {
            pair_device_reset(app);
            hosts_show_code(hosts, app->pair.pairing.beacon.c_str());
        }
        else
        {
            hosts_end_code(hosts);
        }
        break;
    case PairTap::pair:
        pairing_new_try(&app->pair.pairing, hosts);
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
    case PairTap::submit:
        if (!net_pair_code_valid(app->pair.screen.typed))
        {
            break;
        }
        pairing_submit_code(&app->pair.pairing, hosts, app->pair.screen.typed);
        break;
    case PairTap::cancel:
        if (app->pair.screen.mode == PairMode::code)
        {
            hosts_end_code(hosts);
            app->pair.screen.mode = PairMode::device;
        }
        pair_device_reset(app);
        break;
    case PairTap::send_code:
        send_code(hosts->code.digits);
        break;
    case PairTap::retry:
        hosts_show_code(hosts, app->pair.pairing.beacon.c_str());
        break;
    case PairTap::done:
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
            hosts_end_code(hosts);
        }
        if (index >= 0)
        {
            app->screens.home.selected = index;
        }
        return NavAction::home;
    }
    }
    // What is picked now, by what it is (the next frame's list may differ).
    app->pair.pairing.pick = pairing_pick_at(hosts, app->pair.screen.selected);
    return NavAction::none;
}

// --- Drawing ----------------------------------------------------------------

// For testing without devices (--screen pair-typing, pair-code, pair-paired):
// an example of that step over what pair_view found.
void pair_example(App* app, PairView* view)
{
    switch (app->pair.example)
    {
    case 1:
        app->pair.screen.mode = PairMode::device;
        view->step = PairStep::typing;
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
        view->step = PairStep::done;
        view->done_name = "KITCHEN PC";
        view->done_kind = "PICCOLO";
        view->done_granted = "GAMEPAD, REMOTE PLAY, SETTINGS";
        break;
    default:
        break;
    }
}

// Draws PAIR; *tap is what was tapped (pair_tap does it, after the frame)
// and *found_count the list's length it was tapped in.
NavAction draw_pair(App* app, PairTap* tap, int32_t* found_count)
{
    PairLists lists;
    PairView view;
    pair_view(app, &view, &lists);
    pair_example(app, &view);
    *found_count = lists.count;
    return pair_screen_draw(&app->pair.screen, &app->ui, &view, tap);
}
