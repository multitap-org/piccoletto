// The host the modes talk to (HOME's selection, or a guest link's) and what
// it lets this phone use; HOME's list of the paired hosts; this phone as it
// introduces itself; what the app does when the connection changes (hosts_follow).

#include "app_hosts.h"
#include "app.h"

#include "app_ui_modes.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#include "hosts.h"
#include "pairing.h"
#include "net_device_info.h"
#include "net_trust.h"
#include "piccoletto_version.h"
#include "stream_view.h"

// --- The selected host ------------------------------------------------------

// The host the modes talk to: HOME's selection, or a guest link's host
// (HOSTS_GUEST) while one is open.
static const KnownHost* selected_known(const App* app)
{
    return hosts_host(&app->hosts, app->screens.home.selected);
}

bool guest_mode(const App* app)
{
    return app->screens.home.selected == HOSTS_GUEST && app->hosts.guest.set;
}

const char* selected_host(const App* app)
{
    const KnownHost* host = selected_known(app);
    return host != nullptr ? host->name.c_str() : "";
}

// What the selected host lets this phone use: REMOTE PLAY opens remote play
// and the HOTKEY button; SETTINGS opens DEVICES.
bool selected_allows(const App* app, NetCaps cap)
{
    const KnownHost* host = selected_known(app);
    return host != nullptr && (host->granted & cap) != 0;
}

bool selected_full_access(const App* app)
{
    return selected_allows(app, NET_CAP_SETTINGS);
}

// REMOTE PLAY where this phone only watches: a guest link that says so, or
// a paired host that gave REMOTE PLAY without GAMEPAD (the host drops the
// pad of a device without it). No controls are shown and no pad is sent.
bool watch_only(const App* app)
{
    if (app->screen != Screen::remote_play)
    {
        return false;
    }
    if (guest_mode(app))
    {
        return app->hosts.guest.level != NetGuestLevel::play;
    }
    if (app->testing)
    {
        return app->testing_watch;
    }
    return !selected_allows(app, NET_CAP_GAMEPAD);
}

// GAMEPAD or REMOTE PLAY may be opened on the selected host: it grants that
// one. A guest link is for REMOTE PLAY alone: GAMEPAD from it would leave the
// link and connect to a paired host instead. (Testing with --screen: both.)
bool screen_offered(const App* app, Screen mode)
{
    if (app->testing)
    {
        return true;
    }
    if (mode == Screen::gamepad)
    {
        return !guest_mode(app) && selected_allows(app, NET_CAP_GAMEPAD);
    }
    if (mode == Screen::remote_play)
    {
        return selected_allows(app, NET_CAP_STREAM);
    }
    return true;
}

// --- HOME's list ------------------------------------------------------------

// HOME's view of the paired hosts: the modes what each grants opens.
int32_t home_hosts(const App* app, HomeHost* out)
{
    int32_t count = 0;
    for (size_t i = 0; i < app->hosts.known.list.size() && count < MAX_SHOWN_HOSTS; i++)
    {
        const KnownHost* host = &app->hosts.known.list[i];
        HomeHost* shown = &out[count];
        *shown = HomeHost{};
        shown->name = host->name.c_str();
        shown->online = host->online;
        // Its link went silent a moment ago: RECONNECTING (the buttons stay:
        // a try goes to its LAN address, then through its beacon).
        shown->reconnecting = !host->online && (host->reconnecting || app->testing_reconnecting);
        // Not on the LAN now: can it be met across the internet through its
        // beacon (hosts_over_internet)? Neither: HOME says OFFLINE.
        shown->internet = !host->online && hosts_over_internet(&app->hosts, host);
        shown->access.gamepad = (host->granted & NET_CAP_GAMEPAD) != 0;
        shown->access.remote_play = (host->granted & NET_CAP_STREAM) != 0;
        shown->down_kbps = host->down_kbps;
        shown->up_kbps = host->up_kbps;
        // The refresh is offered whenever networking runs: for an OFFLINE host it is the way to try again.
        shown->can_measure = app->hosts.ok;
        shown->measuring = hosts_measuring(&app->hosts, static_cast<int32_t>(i));
        count++;
    }
    return count;
}

// --- FORGET -----------------------------------------------------------------

// FORGET (SETTINGS, or the page): the host at `index` of hosts.known.list is
// unpaired on both sides when it can be told; HOME goes back to the last
// one connected, or the first.
void forget_host(App* app, int32_t index)
{
    SDL_Log("FORGET: %s", app->hosts.known.list[static_cast<size_t>(index)].name.c_str());
    hosts_forget(&app->hosts, index);
    // Another one on the card (it may stay in the list until its host is told).
    int32_t order[MAX_SHOWN_HOSTS] = {};
    int32_t count = hosts_by_name(&app->hosts, order, MAX_SHOWN_HOSTS);
    int32_t shown = hosts_first_shown(&app->hosts);
    if (shown == index)
    {
        shown = count >= 2 && order[0] == index ? order[1] : order[0];
    }
    app->screens.home.selected = shown;
}

// --- This phone -------------------------------------------------------------

// This phone as its hello tells it (net_pairing.h), filled as piccolo fills
// its own (frontends-common's net_device_info_fill): its name, piccoletto,
// what a piccoletto offers and uses (multitap-net's kind tables: nothing;
// GAMEPAD, REMOTE PLAY and SETTINGS), and its build proof when this is a
// signed release (only tags are signed). A proof not kept yet is fetched on a
// thread of its own and used from the next launch. Called once at start.
void device_info(const App* app, NetDeviceInfo* info)
{
    *info = NetDeviceInfo{};
    bool tried = false;
    net_device_info_fill(info, app->settings.phone_name, NetAppKind::piccoletto, net_app_kind_offers(NetAppKind::piccoletto),
                         net_app_kind_uses(NetAppKind::piccoletto), PICCOLETTO_VERSION, app->files.settings_folder.c_str(), &tried);
    SDL_Log("Network: this build is %s", info->record_size > 0 ? "signed" : "unsigned");
}

// Starts networking (hosts_create) when it isn't running: at start, and
// again from PAIR's TRY AGAIN (a phone's network comes back). hosts_create
// undoes what it did when it fails, so it can be called again.
void networking_start(App* app)
{
    if (app->hosts.ok || app->files.settings_folder.empty())
    {
        return;
    }
    NetDeviceInfo info;
    device_info(app, &info);
    app->hosts.discovery_port = NET_DISCOVERY_PORT;   // always discoverable while open (Andrés, 2026-12-17)
    hosts_create(&app->hosts, app->files.settings_folder.c_str(), &info);
    hosts_set_user_name(&app->hosts, app->settings.user_name);
    if (app->screens.home.selected != HOSTS_GUEST)
    {
        app->screens.home.selected = hosts_first_shown(&app->hosts);   // the last one connected
    }
}

// --- Following the connection -----------------------------------------------

// Every frame after hosts_update: what the app does about the connection (the
// twin of piccolo's net_update). The modes need the host (Andrés): when the
// connection drops, or can't be made, back to HOME; the host took REMOTE PLAY
// away while it plays (the caps event; the host already stopped what it no
// longer allows): GAMEPAD; SETTINGS taken away: DEVICES closes.
// HOME's host stays the same one when the list changes (one more, one less);
// if it was the one that left, the last one connected.
static void keep_selected(App* app)
{
    HomeScreen* home = &app->screens.home;
    if (home->selected == HOSTS_GUEST)
    {
        return;
    }
    const HostsKnown* known = &app->hosts.known;
    if (app->screens.home_generation != known->generation)
    {
        app->screens.home_generation = known->generation;
        home->selected = hosts_first_shown(&app->hosts);
        for (size_t i = 0; i < known->list.size(); i++)
        {
            if (std::memcmp(known->list[i].key, app->screens.home_key, NET_KEY_SIZE) == 0)
            {
                home->selected = static_cast<int32_t>(i);
            }
        }
    }
    const KnownHost* host = hosts_host(&app->hosts, home->selected);
    if (host != nullptr)
    {
        std::memcpy(app->screens.home_key, host->key, NET_KEY_SIZE);
    }
}

void hosts_follow(App* app)
{
    keep_selected(app);
    bool on_pad_screen = app->screen == Screen::gamepad || app->screen == Screen::remote_play;
    if (on_pad_screen && app->hosts.link.status == LinkStatus::failed && !app->testing && !guest_mode(app))
    {
        SDL_Log("Network: lost %s (%s): HOME", selected_host(app),
                net_client_refusal_english(app->hosts.link.refusal));
        leave_mode(app);
    }
    // A guest whose visit ended (kicked, the host ended it, the connection
    // went) stays on REMOTE PLAY with the card that says why until OK: the
    // last picture goes, so the page shows the card too (it shows it only
    // where no picture is).
    if (app->screen == Screen::remote_play && guest_mode(app) && app->hosts.link.status == LinkStatus::failed &&
        app->stream.view.has_picture && !app->testing)
    {
        SDL_Log("Network: the guest visit ended (%s)", net_client_refusal_english(app->hosts.link.refusal));
        stream_view_clear(&app->stream.view);
    }
    if (app->screen == Screen::remote_play && !selected_allows(app, NET_CAP_STREAM) && !app->testing)
    {
        SDL_Log("Network: %s took REMOTE PLAY away: GAMEPAD", selected_host(app));
        go_to(app, Screen::gamepad);
    }
    if (app->overlays.devices_open && !selected_full_access(app) && !app->testing)
    {
        app->overlays.devices_open = false;
    }
    // A piccolo picked this phone in its PAIR A DEVICE and asks to pair
    // (Andrés, 2026-12-17: every flow works both ways): PAIR opens on
    // GENERATE PAIRING CODE with the request's code, for that piccolo's user
    // to type there (and tick). Decided by me (check): never over GAMEPAD or
    // REMOTE PLAY (a game isn't cut; the request waits its 5 minutes and pops
    // up once back on HOME), nor over a PAIR A DEVICE try of this phone's own.
    bool own_try = app->hosts.pair.try_.step != NetPairStep::list;
    if (pairing_request_up(&app->hosts) && !on_pad_screen && !app->testing && !own_try)
    {
        if (app->screen != Screen::pair)
        {
            SDL_Log("Pairing: %s asks to pair with this phone: PAIR", app->hosts.code.offer.request_info.name);
            go_to(app, Screen::pair);
        }
        app->pair.screen.mode = PairMode::code;
    }
}
