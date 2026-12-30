// The connection to one host: connecting (the LAN first, then its beacon),
// what happens when it is ready, leaving, FORGET on both sides, and the
// connection as the pads' status shows it.

#include "host_link.h"

#include "discovery.h"
#include "host_ports.h"
#include "host_texts.h"
#include "known_hosts.h"
#include "pairing.h"
#include "remote_stream.h"
#include "speed_test.h"

// --- Leaving ----------------------------------------------------------------

void hosts_disconnect(Hosts* hosts)
{
    // (FORGET's connection, net_client_unpair_when_reachable, isn't the
    // pads' to close: it ends by itself.)
    if (hosts->ok && !net_client_unpairing(&hosts->net.client))
    {
        net_client_service_lock(&hosts->net);
        net_client_service_set_stream(&hosts->net, 0);   // stream_stop first; the picture and audio go
        net_client_close(&hosts->net.client);   // (a beacon lookup still running is dropped by the client)
        net_client_service_unlock(&hosts->net);
    }
    speed_test_stop(hosts);
    hosts_forget_state(hosts);
    hosts->link.connect_pending = false;
    hosts->ports.devices_wanted = false;   // the next mode asks again if it shows DEVICES
    hosts->measure_wanted = false;
    hosts->measure_only = false;
    hosts->link.status = LinkStatus::idle;
    hosts->link.linked = -1;
}

void hosts_cancel(Hosts* hosts)
{
    pairing_back_to_list(hosts);
    hosts_disconnect(hosts);
}

// --- Connecting -------------------------------------------------------------

// The connection is in use (a beacon's lookup for it included: the client is
// `meeting` meanwhile).
bool host_link_busy(const Hosts* hosts)
{
    return hosts->net.client.state != NetClientState::idle;
}

// The connection to `index` can't start yet: the last one is still closing, or
// it isn't known yet whether the guest link is a public room's.
static bool must_wait(const Hosts* hosts, int32_t index)
{
    return host_link_busy(hosts) || (index == HOSTS_GUEST && hosts->guest.lookup.looking);
}

// The beacon a host is met through: its own, or the default one for hosts
// paired on the LAN (and links without one).
static const char* beacon_or_default(const std::string& beacon)
{
    return beacon.empty() ? NET_BEACON_DEFAULT_SERVER : beacon.c_str();
}

// Connects to the known host `index` as an already paired device: on the
// LAN when it's there (answering discovery, or never met across the
// internet, unless that try just got no answer), else through its beacon by
// name (multitap-net's *_named calls: the client looks the beacon up on its
// own thread for UDP hole punching, then WebRTC; in a browser WebRTC at once).
bool host_link_start(Hosts* hosts, int32_t index)
{
    hosts->guest.ended = false;
    if (index == HOSTS_GUEST)
    {
        // A guest link: only through its beacon.
        if (!hosts->guest.set)
        {
            return false;
        }
        hosts->link.connecting_to = NetAddress{};
        const HostsGuest* guest = &hosts->guest;
        const char* beacon = beacon_or_default(guest->beacon);
        if (guest->is_public)
        {
            return net_client_join_public_named(&hosts->net.client, beacon, &guest->link, guest->host_check);
        }
        return net_client_join_guest_named(&hosts->net.client, beacon, &guest->link);
    }
    const KnownHost* host = &hosts->known.list[static_cast<size_t>(index)];
    if (hosts->lan && host->address.port != 0 && (host->online || !host->internet) && !hosts->link.lan_failed)
    {
        hosts->link.connecting_to = host->address;
        return net_client_connect(&hosts->net.client, host->address, false);
    }
    hosts->link.connecting_to = NetAddress{};
    return net_client_connect_beacon_named(&hosts->net.client, beacon_or_default(host->beacon), static_cast<uint32_t>(index));
}

void host_link_set_name(Hosts* hosts, bool guest)
{
    bool player = guest && hosts->stream.user_name[0] != '\0';
    net_client_set_name(&hosts->net.client, player ? hosts->stream.user_name : hosts->device_info.name);
}

bool host_link_connect_locked(Hosts* hosts, int32_t index)
{
    hosts->measure_only = false;   // a mode wants the connection: it stays
    bool guest = index == HOSTS_GUEST && hosts->guest.set;
    if (!hosts->ok || (!guest && (index < 0 || index >= static_cast<int32_t>(hosts->known.list.size()))))
    {
        return false;
    }
    if (hosts->link.status == LinkStatus::ready && hosts->link.linked == index)
    {
        return true;   // already connected (GAMEPAD to REMOTE PLAY)
    }
    if (net_client_unpairing(&hosts->net.client))
    {
        return false;   // FORGET is using the connection
    }
    hosts_disconnect(hosts);
    host_link_set_name(hosts, guest);
    hosts->link.status = LinkStatus::connecting;
    hosts->link.linked = index;
    hosts->link.refusal = NetClientRefusal::none;
    hosts->link.lan_failed = false;
    // The last connection may still be closing (HOME, then a mode right
    // away): then hosts_update connects once it's gone.
    hosts->link.connect_pending = must_wait(hosts, index);
    if (!hosts->link.connect_pending && !host_link_start(hosts, index))
    {
        hosts->link.status = LinkStatus::failed;
        hosts->link.refusal = NetClientRefusal::connection;
        return false;
    }
    return true;
}

bool hosts_connect(Hosts* hosts, int32_t index)
{
    net_client_service_lock(&hosts->net);
    bool started = host_link_connect_locked(hosts, index);
    net_client_service_unlock(&hosts->net);
    return started;
}

// --- Ready ------------------------------------------------------------------

static void on_ready(Hosts* hosts, const NetClientEvent* event, NetAddress address, bool pairing)
{
    if (event->guest)
    {
        // The link's host proved the token: nothing to save.
        hosts->guest.level = event->guest_level;
        hosts->link.status = LinkStatus::ready;
        hosts->link.linked = HOSTS_GUEST;
        SDL_Log("Network: joined %s's game as a guest (%s)", hosts->guest.host.name.c_str(),
                event->guest_level == NetGuestLevel::play ? "watch + play" : "watch");
        return;
    }
    if (event->newly_paired)
    {
        known_hosts_rebuild(hosts);
    }
    if (event->device < 0 || event->device >= static_cast<int32_t>(hosts->known.list.size()))
    {
        return;
    }
    KnownHost* host = &hosts->known.list[static_cast<size_t>(event->device)];
    bool internet = hosts->net.client.via_beacon || hosts->net.client.via_signal;
    if (!internet)
    {
        host->address = address;
    }
    host->internet = internet;
    host->unreachable = false;
    // (Its beacon is in its record: the client wrote the one it came
    // through; known_hosts_refresh brings it here.)
    host->granted = event->caps;
    host->kind = event->host.kind;
    known_hosts_write_info(hosts, host);
    discovery_match_known(hosts);   // (a host just paired on the LAN: answering at the address learnt now)
    // Pairing (PAIR A DEVICE's try took the event: done), also with a host
    // that already knows us (and we it): it welcomes us without asking for
    // the code. Paired all the same.
    if (event->newly_paired || pairing)
    {
        SDL_Log("Network: paired with %s", host->name.c_str());
        // Paired: the modes connect again when they're opened.
        net_client_close(&hosts->net.client);
        return;
    }
    hosts->link.status = LinkStatus::ready;
    hosts->link.linked = event->device;
    known_hosts_set_last(hosts, host);
    SDL_Log("Network: connected to %s (may use: %s)", host->name.c_str(), net_caps_name(host->granted).c_str());
}

// --- FORGET -----------------------------------------------------------------

static void forget_locked(Hosts* hosts, int32_t index)
{
    if (!hosts->ok || index < 0 || index >= static_cast<int32_t>(hosts->known.list.size()))
    {
        return;
    }
    NetClient* client = &hosts->net.client;
    const KnownHost* host = &hosts->known.list[static_cast<size_t>(index)];
    if (net_client_unpairing(client) && std::memcmp(client->unpair_key, host->key, NET_KEY_SIZE) == 0)
    {
        return;   // FORGET tapped again while the first is on its way to this host
    }
    uint8_t key[NET_KEY_SIZE];
    std::memcpy(key, host->key, NET_KEY_SIZE);
    bool connected = hosts->link.status == LinkStatus::ready && hosts->link.linked == index;
    // multitap-net's net_client_unpair_when_reachable, as piccolo's: told at
    // once when connected to it; connected to just to tell it when it
    // answers on the LAN; else (or when it doesn't answer, says no, or turns
    // out to be another device) forgotten here only. Whatever comes of it the
    // host is gone here, so its hosts.cfg section goes now; the list follows
    // the device file once that connection is over (hosts_update).
    const NetAddress* address = host->online && host->address.port != 0 ? &host->address : nullptr;
    net_client_unpair_when_reachable(client, static_cast<uint32_t>(index), address);
    known_hosts_forget_info(hosts, key);
    if (net_client_unpairing(client))
    {
        hosts->link.connecting_to = host->address;
        return;
    }
    if (connected)
    {
        hosts->link.status = LinkStatus::idle;
        hosts->link.linked = -1;
    }
    known_hosts_rebuild(hosts);
    known_hosts_removed(hosts, index);
}

void hosts_forget(Hosts* hosts, int32_t index)
{
    net_client_service_lock(&hosts->net);
    forget_locked(hosts, index);
    net_client_service_unlock(&hosts->net);
}

// --- The pads' status -------------------------------------------------------

PadLink hosts_pad_link(const Hosts* hosts)
{
    PadLink link;
    link.ping_ms = hosts->link.stats.round_trip_ms;
    link.loss = hosts->link.stats.loss;
    if (hosts->link.status == LinkStatus::ready && hosts->link.has_stats)
    {
        link.state = LinkShown::ready;
        link.silent_ms = hosts->link.silent_ms;
    }
    else if (hosts->link.status == LinkStatus::connecting || hosts->link.status == LinkStatus::ready)
    {
        link.state = LinkShown::connecting;
    }
    return link;
}

// --- What the connection reported --------------------------------------------

// An event of the connection that was closed to make room for a new one:
// the new one (`linked`) hasn't been started yet (connect_pending: it waits
// for the old one to be gone), so what the client reports is still the old
// one's. (Not while a pairing has the client, `pairing`: those are its own.
// FORGET's connection reports nothing: net_client_unpair_when_reachable keeps it.)
static bool stale_event(const Hosts* hosts, bool pairing)
{
    return hosts->link.connect_pending && !pairing;
}

// A connection for the pads is up (not a pairing, not FORGET's): each part
// starts over, the host is asked what the screens show, the speed test runs
// when it is due.
static void session_start(Hosts* hosts)
{
    hosts->link.next_stats = 0.0;   // the first ping right away
    hosts_forget_state(hosts);
    host_ports_link_ready(hosts);
    remote_stream_link_ready(hosts);
    if (hosts->link.linked == HOSTS_GUEST)
    {
        // A guest: its port comes by itself; no speed test, no controllers.
        hosts->guest.port = NET_GUEST_NO_PORT;
        hosts->measure_wanted = false;
        return;
    }
    host_ports_request_controllers(hosts);
    const KnownHost* host = &hosts->known.list[static_cast<size_t>(hosts->link.linked)];
    // Any paired level may run it (Andrés, 2026-11-20).
    if (!host->measured || hosts->measure_wanted)
    {
        speed_test_start(hosts);
    }
    hosts->measure_wanted = false;
}

void host_link_ready(Hosts* hosts, const NetClientEvent* event, bool pairing)
{
    if (stale_event(hosts, pairing))
    {
        return;   // the connection being closed got through just before: it is on its way out
    }
    if (hosts->link.status != LinkStatus::connecting && !pairing)
    {
        // Nothing waits for a connection: it got through after it
        // was left (hosts_disconnect, CANCEL, before this drain) and
        // its close is on the way. It doesn't come back as connected.
        SDL_Log("Network: a connection left before it was up got through; it is closing");
        net_client_close(&hosts->net.client);
        return;
    }
    on_ready(hosts, event, hosts->link.connecting_to, pairing);
    if (hosts->link.status == LinkStatus::ready)
    {
        session_start(hosts);
    }
}

// The host unpaired us: net_client dropped it from our list.
void host_link_unpaired(Hosts* hosts)
{
    SDL_Log("Network: the host unpaired this phone");
    if (hosts->link.linked >= 0 && hosts->link.linked < static_cast<int32_t>(hosts->known.list.size()))
    {
        known_hosts_forget_info(hosts, hosts->known.list[static_cast<size_t>(hosts->link.linked)].key);
    }
    int32_t gone = hosts->link.linked;
    known_hosts_rebuild(hosts);
    hosts->link.status = LinkStatus::failed;
    hosts->link.linked = -1;
    if (gone >= 0)
    {
        known_hosts_removed(hosts, gone);   // (its connection is already over)
    }
    hosts->link.refusal = NetClientRefusal::not_paired;
}

// What the host lets us use changed (a guest: its level).
void host_link_caps(Hosts* hosts, const NetClientEvent* event)
{
    if (event->guest)
    {
        hosts->guest.level = event->guest_level;
        SDL_Log("Network: the host set this guest to %s",
                event->guest_level == NetGuestLevel::play ? "watch + play" : "watch");
        return;
    }
    if (hosts->link.linked >= 0 && hosts->link.linked < static_cast<int32_t>(hosts->known.list.size()))
    {
        KnownHost* host = &hosts->known.list[static_cast<size_t>(hosts->link.linked)];
        // Told live (and in the welcome when it changed offline). The
        // UI reads host->granted each frame; the host already stopped
        // what it no longer lets us use (the stream, headless).
        SDL_Log("Network: %s lets this phone use: %s", host->name.c_str(), net_caps_name(event->caps).c_str());
        host->granted = event->caps;
        // SETTINGS granted with DEVICES wanted: ask now; taken away: the list goes.
        if ((event->caps & NET_CAP_SETTINGS) != 0)
        {
            host_ports_request(hosts);
        }
        else
        {
            host_ports_forget_devices(hosts);
        }
    }
}

// A connection that didn't come up, and why.
void host_link_refused(Hosts* hosts, const NetClientEvent* event, bool pairing)
{
    if (stale_event(hosts, pairing))
    {
        // The connection we closed while it was still connecting
        // reports its end: not the new host's failure (it was taken
        // for it: back to HOME, or a needless try through the beacon).
        SDL_Log("Network: the connection left before it was up has closed");
        return;
    }
    SDL_Log("Network: refused (%s)", net_client_refusal_english(event->refusal));
    hosts->link.refusal = event->refusal;
    // (A pairing's refusal is its try's: it took the event first. Welcomed
    // by a host we don't know while pairing, unknown_host: it still lists
    // this phone, forgotten here and not there; the try's notice says to
    // remove it there first.)
    // A host paired on the LAN that didn't answer at its LAN address
    // (the phone left home): through the default beacon instead,
    // once this connection is gone (Andrés, 2026-11-21).
    if (hosts->link.status == LinkStatus::connecting && event->refusal == NetClientRefusal::connection &&
        hosts->link.connecting_to.port != 0 && !hosts->link.lan_failed && hosts->link.linked >= 0 &&
        hosts->link.linked < static_cast<int32_t>(hosts->known.list.size()) &&
        !hosts->known.list[static_cast<size_t>(hosts->link.linked)].online)
    {
        SDL_Log("Network: no answer on the LAN; through the beacon");
        hosts->link.lan_failed = true;
        hosts->link.connect_pending = true;
        hosts->link.refusal = NetClientRefusal::none;
        return;
    }
    if (hosts->link.status == LinkStatus::connecting)
    {
        // Nobody there, on the LAN or through its beacon: OFFLINE on
        // HOME until it answers again. (A host that answered and said
        // no is there.)
        bool nobody = event->refusal == NetClientRefusal::connection ||
                      event->refusal == NetClientRefusal::beacon_unreachable ||
                      event->refusal == NetClientRefusal::host_offline ||
                      event->refusal == NetClientRefusal::no_route;
        if (nobody && hosts->link.linked >= 0 && hosts->link.linked < static_cast<int32_t>(hosts->known.list.size()))
        {
            hosts->known.list[static_cast<size_t>(hosts->link.linked)].unreachable = true;
        }
        hosts->link.status = LinkStatus::failed;
        hosts->measure_wanted = false;
        hosts->measure_only = false;
    }
}

void host_link_closed(Hosts* hosts, const NetClientEvent* event)
{
    speed_test_stop(hosts);
    hosts_forget_state(hosts);
    if (hosts->link.status == LinkStatus::ready)
    {
        hosts->link.status = LinkStatus::failed;
        hosts->link.refusal = NetClientRefusal::connection;
        // A guest the host said goodbye to: why.
        if (event->guest && event->guest_bye == NetGuestBye::kicked)
        {
            hosts->link.refusal = NetClientRefusal::guest_kicked;
        }
        else if (event->guest && event->guest_bye == NetGuestBye::ended)
        {
            hosts->link.refusal = NetClientRefusal::guest_link;
            hosts->guest.ended = true;
        }
    }
}

// Every frame, after the events: the connection that waited (must_wait)
// starts, and the ready one's ping and loss are read.
void host_link_update(Hosts* hosts, double now)
{
    if (hosts->link.connect_pending && !must_wait(hosts, hosts->link.linked))
    {
        hosts->link.connect_pending = false;
        bool valid = hosts->link.linked == HOSTS_GUEST ||
                     (hosts->link.linked >= 0 && hosts->link.linked < static_cast<int32_t>(hosts->known.list.size()));
        if (!valid || !host_link_start(hosts, hosts->link.linked))
        {
            hosts->link.status = LinkStatus::failed;
            hosts->link.refusal = NetClientRefusal::connection;
        }
    }
    hosts->link.silent_ms = hosts->link.status == LinkStatus::ready ? net_client_silent_ms(&hosts->net.client) : 0;
    if (hosts->link.status != LinkStatus::ready)
    {
        hosts->link.has_stats = false;
    }
    else if (now >= hosts->link.next_stats)
    {
        hosts->link.next_stats = now + STATS_SECONDS;
        hosts->link.has_stats = net_client_stats(&hosts->net.client, &hosts->link.stats);
    }
}
