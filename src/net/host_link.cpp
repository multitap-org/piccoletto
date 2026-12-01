// The connection to one host: connecting (the LAN first, then its beacon),
// what happens when it is ready, leaving, FORGET on both sides, and the
// connection as the pads' status shows it.

#include "host_link.h"

#include "beacon_lookup.h"
#include "discovery.h"
#include "known_hosts.h"
#include "speed_test.h"

// --- Leaving ----------------------------------------------------------------

void hosts_disconnect(Hosts* hosts)
{
    if (hosts->ok && hosts->link.pending_unpair < 0)
    {
        net_client_service_lock(&hosts->net);
        net_client_service_set_stream(&hosts->net, 0);   // stream_stop first; the picture and audio go
        net_client_close(&hosts->net.client);
        hosts->resolve.cancelled = true;   // a lookup still running is dropped when it ends
        hosts->resolve.queued = false;     // ... and an ENTER A CODE waiting for it with it
        net_client_service_unlock(&hosts->net);
    }
    speed_test_stop(hosts);
    hosts->link.has_stats = false;
    hosts->link.connect_pending = false;
    hosts->stream.pause_offered = false;
    hosts->ports.devices_wanted = false;   // the next mode asks again if it shows DEVICES
    hosts->ports.devices_known = false;
    hosts->ports.devices.clear();
    hosts->measure_wanted = false;
    hosts->measure_only = false;
    hosts->link.status = LinkStatus::idle;
    hosts->link.linked = -1;
}

void hosts_cancel(Hosts* hosts)
{
    hosts_disconnect(hosts);
    hosts->pair.status = PairStatus::idle;
    hosts->pair.code_needed = false;
}

// --- Connecting -------------------------------------------------------------

// The connection is in use: running, or a beacon lookup hasn't ended (even
// one nobody wants any more: the next connection waits for it).
bool host_link_busy(const Hosts* hosts)
{
    return hosts->net.client.state != NetClientState::idle || hosts->resolve.thread != nullptr;
}

// Connects to the known host `index` as an already paired device: on the
// LAN when it's there (answering discovery, or never met across the
// internet, unless that try just got no answer), else through its beacon
// (the default one for hosts paired on the LAN): its addresses looked up first (UDP
// hole punching, then WebRTC); in a browser WebRTC through the signaling.
bool host_link_start(Hosts* hosts, int32_t index)
{
    hosts->guest.ended = false;
    if (index == HOSTS_GUEST)
    {
        // A guest link: only through its beacon (UDP, then WebRTC).
        if (!hosts->guest.set)
        {
            return false;
        }
        hosts->link.connecting_to = NetAddress{};
        beacon_lookup_use(hosts, hosts->guest.beacon);
        if (hosts->lan)
        {
            if (!beacon_lookup_start(hosts, hosts->guest.beacon))
            {
                return false;
            }
            hosts->resolve.pairing = false;
            hosts->resolve.index = HOSTS_GUEST;
            return true;
        }
        return net_client_join_guest(&hosts->net.client, &hosts->guest.link, nullptr, 0);
    }
    const KnownHost* host = &hosts->known.list[static_cast<size_t>(index)];
    if (hosts->lan && host->address.port != 0 && (host->online || !host->internet) && !hosts->link.lan_failed)
    {
        hosts->link.connecting_to = host->address;
        return net_client_connect(&hosts->net.client, host->address, false);
    }
    hosts->link.connecting_to = NetAddress{};
    beacon_lookup_use(hosts, host->beacon);
    if (hosts->lan)
    {
        if (!beacon_lookup_start(hosts, host->beacon))
        {
            return false;
        }
        hosts->resolve.pairing = false;
        hosts->resolve.index = index;
        return true;
    }
    return net_client_connect_beacon(&hosts->net.client, nullptr, 0, static_cast<uint32_t>(index));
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
    if (hosts->link.pending_unpair >= 0)
    {
        return false;   // FORGET is using the connection
    }
    hosts_disconnect(hosts);
    hosts->link.status = LinkStatus::connecting;
    hosts->link.linked = index;
    hosts->link.refusal = NetClientRefusal::none;
    hosts->link.lan_failed = false;
    // The last connection may still be closing (HOME, then a mode right
    // away): then hosts_update connects once it's gone.
    hosts->link.connect_pending = host_link_busy(hosts);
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

void host_link_on_ready(Hosts* hosts, const NetClientEvent* event, NetAddress address)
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
    if (event->newly_paired && internet)
    {
        host->beacon = hosts->pair.beacon;
    }
    host->granted = event->caps;
    host->kind = event->host.kind;
    known_hosts_write_info(hosts, host);
    discovery_match_known(hosts);   // (a host just paired on the LAN: answering at the address learnt now)
    // Pairing with a host that already knows us (and we it): it welcomes us
    // without asking for the code. Paired all the same.
    if (event->newly_paired || hosts->pair.status == PairStatus::busy)
    {
        SDL_Log("Network: paired with %s", host->name.c_str());
        hosts->pair.status = PairStatus::paired;
        hosts->pair.paired_index = event->device;
        // Paired: the modes connect again when they're opened.
        net_client_close(&hosts->net.client);
        return;
    }
    hosts->link.status = LinkStatus::ready;
    hosts->link.linked = event->device;
    SDL_Log("Network: connected to %s (may use: %s)", host->name.c_str(), net_caps_name(host->granted).c_str());
}

// --- FORGET -----------------------------------------------------------------

static void forget_locked(Hosts* hosts, int32_t index)
{
    if (!hosts->ok || index < 0 || index >= static_cast<int32_t>(hosts->known.list.size()))
    {
        return;
    }
    if (hosts->link.pending_unpair == index)
    {
        return;   // FORGET tapped again while the first is on its way to this host
    }
    // Connected to it now: tell it right away.
    if (hosts->link.status == LinkStatus::ready && hosts->link.linked == index)
    {
        uint8_t key[NET_KEY_SIZE];
        std::memcpy(key, hosts->known.list[static_cast<size_t>(index)].key, NET_KEY_SIZE);
        net_client_unpair(&hosts->net.client, static_cast<uint32_t>(index));
        hosts->link.status = LinkStatus::idle;
        hosts->link.linked = -1;
        known_hosts_forget_info(hosts, key);
        known_hosts_rebuild(hosts);
        known_hosts_removed(hosts, index);
        return;
    }
    // Reachable: connect to tell it (hosts_update finishes it); else only here.
    const KnownHost* host = &hosts->known.list[static_cast<size_t>(index)];
    if (host->online && host->address.port != 0 && hosts->net.client.state == NetClientState::idle &&
        net_client_connect(&hosts->net.client, host->address, false))
    {
        hosts->link.pending_unpair = index;
        hosts->link.connecting_to = host->address;
        return;
    }
    known_hosts_forget_here(hosts, index);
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
    }
    else if (hosts->link.status == LinkStatus::connecting || hosts->link.status == LinkStatus::ready)
    {
        link.state = LinkShown::connecting;
    }
    return link;
}
