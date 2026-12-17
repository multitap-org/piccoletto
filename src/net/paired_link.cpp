// The paired links (Andrés, 2026-12-17: "tenemos que tener siempre una
// conexión básica entre devices aunque no esté usando features"): multitap-net's
// NetPairedLinks holds a quiet connection to every paired host at its LAN
// address, on a thread of its own. Here: which hosts (every paired one with a
// LAN address), what the links said, and what HOME shows from them
// (KnownHost::online, remote).
//
// Light (Andrés, 2026-12-17: a keepalive that shows "connected" and nothing
// more, and takes none of the host's 8 places): the host counts a link apart
// and shows it nowhere, so it stays up while GAMEPAD or REMOTE PLAY run on
// the modes' connection to the same host. That connection has its own timers
// (multitap-net's NET_SESSION_*: it holds through a silence up to 60 s,
// host_link.cpp and held_connecting.h); the link going down doesn't touch it
// (Andrés, 2026-12-17, replacing "a lost link shortens the mode's
// connection").
//
// The timers are multitap-net's (net_timing.h, NET_LINK_*). ONLINE: the
// host's link is up, or the modes' connection to it on the LAN is up and
// heard. RECONNECTING: not ONLINE, and its link went silent (timed out) less
// than NET_LINK_RECONNECTING_SECONDS ago, or the modes' connection to it is
// silent (NET_SESSION_SILENT_MS): tried again all the while (every
// NET_LINK_RETRY_SECONDS after its 1 s timeout; discovery gives a new
// address). RECONNECTING comes before REMOTE (decided by me, check: a link
// that was up on the LAN a second ago is most likely a stall; the beacon
// keeps a registration a while after a host is gone), and HOME's buttons
// stay as REMOTE's or OFFLINE's would be (it can still be met through the
// beacon). REMOTE: neither, and the default beacon says it's registered
// there (asked every NET_LINK_PRESENCE_SECONDS), or the modes' connection
// to it went through the beacon. OFFLINE: none of these. Decided by me
// (check): presence asks the default beacon only; a host paired through
// another one shows REMOTE only while connected through it.
//
// In a browser (no LAN, no UDP: hosts.h) the same light link per paired host
// goes through the beacon (WebRTC, its signaling: NetPairedLinkWant's
// beacon), with NetHost's own pings over the data channel (the same 150 ms,
// down after 1 s), so FORGET and a change of what it lets this phone use
// arrive at once there too. REMOTE: its link is up, or the modes' connection
// to it, or its first try hasn't ended yet (HOME doesn't hide every button
// while it tries); RECONNECTING as above; OFFLINE once a try found nobody.
// At most NET_PAIRED_LINKS_REMOTE_MAX hosts (more keep the old rule).

#include "paired_link.h"

#include "known_hosts.h"

// On the LAN, or (a browser) through the beacon.
void paired_link_start(Hosts* hosts, const NetKeypair* identity)
{
    if (hosts->paired.running)
    {
        return;
    }
    hosts->paired.running = net_paired_links_start(&hosts->paired.links, identity, &hosts->device_info,
                                                   hosts->trust_path.c_str());
    if (!hosts->paired.running)
    {
        SDL_Log("Network: no paired links (presence comes only from discovery)");
        return;
    }
    if (hosts->lan)
    {
        // Presence through the beacon is UDP (a browser's links say it themselves).
        net_paired_links_set_beacon(&hosts->paired.links, NET_BEACON_DEFAULT_SERVER);
    }
    hosts->paired.wants.reserve(NET_PAIRED_LINKS_MAX);
}

void paired_link_stop(Hosts* hosts)
{
    if (hosts->paired.running)
    {
        net_paired_links_stop(&hosts->paired.links);
        hosts->paired.running = false;
    }
}

void paired_link_set_name(Hosts* hosts, const char* phone_name)
{
    if (hosts->paired.running)
    {
        net_paired_links_set_name(&hosts->paired.links, phone_name);
    }
}

static int32_t host_by_key(const Hosts* hosts, const uint8_t* key)
{
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        if (std::memcmp(hosts->known.list[i].key, key, NET_KEY_SIZE) == 0)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

// What the links said since the last frame. A host's own word (what it lets
// us use) is also saved in the paired list by the link's client; the list here
// follows it (known_hosts_refresh), `granted` at once so HOME's buttons
// change this frame.
static void take_events(Hosts* hosts)
{
    net_paired_links_take_events(&hosts->paired.links, &hosts->paired.events);
    for (size_t e = 0; e < hosts->paired.events.size(); e++)
    {
        const NetPairedLinkEvent* event = &hosts->paired.events[e];
        int32_t index = host_by_key(hosts, event->key);
        KnownHost* host = index >= 0 ? &hosts->known.list[static_cast<size_t>(index)] : nullptr;
        const char* name = host != nullptr ? host->name.c_str() : "?";
        switch (event->type)
        {
        case NetPairedLinkEventType::up:
            SDL_Log("Network: %s is online (paired link; it lets this phone use: %s)", name,
                    net_caps_name(event->caps).c_str());
            if (host != nullptr)
            {
                host->granted = event->caps;
            }
            break;
        case NetPairedLinkEventType::down:
            SDL_Log("Network: %s stopped answering (paired link closed)", name);
            break;
        case NetPairedLinkEventType::caps:
            SDL_Log("Network: %s lets this phone use: %s (paired link)", name, net_caps_name(event->caps).c_str());
            if (host != nullptr)
            {
                host->granted = event->caps;
            }
            break;
        case NetPairedLinkEventType::unpaired:
            // It forgot this phone: the link's client took it out of the
            // paired list; HOME drops it once the list follows (hosts_update).
            SDL_Log("Network: %s unpaired this phone (paired link)", name);
            known_hosts_forget_info(hosts, event->key);
            break;
        }
    }
}

// Every frame (hosts_update, under the connection's lock, after the device
// file was followed): the hosts to hold, what the links said, and each host's
// ONLINE / RECONNECTING / REMOTE.
void paired_link_update(Hosts* hosts)
{
    if (!hosts->paired.running)
    {
        return;
    }
    // The modes' connection, when it's up to a paired host. Its link stays up
    // beside it (a link takes no place on the host).
    int32_t linked = hosts->link.linked;
    bool feature = hosts->link.status == LinkStatus::ready && linked >= 0 &&
                   linked < static_cast<int32_t>(hosts->known.list.size());
    bool feature_lan = feature && !hosts->net.client.via_beacon && !hosts->net.client.via_signal;
    // Silent from NET_SESSION_SILENT_MS (heard again at the next datagram of
    // any kind: multitap-net counts from it, so a ping's answer ends it and
    // a lossy path doesn't flicker on acks alone). RECONNECTING through it
    // lasts NET_LINK_RECONNECTING_SECONDS, as a link's does; then OFFLINE
    // while the session holds on.
    constexpr uint32_t RECONNECTING_MS = static_cast<uint32_t>(NET_LINK_RECONNECTING_SECONDS * 1000.0);
    bool feature_silent = feature && hosts->link.silent_ms >= NET_SESSION_SILENT_MS;
    bool feature_lost = feature_silent && hosts->link.silent_ms >= NET_SESSION_SILENT_MS + RECONNECTING_MS;
    // Every paired host with a LAN address (the last one it was reached at,
    // or where discovery found it now); in a browser every paired host,
    // through its beacon.
    hosts->paired.wants.resize(hosts->known.list.size());
    uint32_t count = 0;
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        const KnownHost* host = &hosts->known.list[i];
        if (hosts->lan && host->address.port == 0)
        {
            continue;
        }
        NetPairedLinkWant* want = &hosts->paired.wants[count];
        count++;
        std::memcpy(want->key, host->key, NET_KEY_SIZE);
        want->address = hosts->lan ? host->address : NetAddress{};
        want->beacon = hosts->lan ? "" : (host->beacon.empty() ? NET_BEACON_DEFAULT_SERVER : host->beacon.c_str());
    }
    net_paired_links_sync(&hosts->paired.links, hosts->paired.wants.data(), count);
    take_events(hosts);
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        KnownHost* host = &hosts->known.list[i];
        bool modes = feature && static_cast<int32_t>(i) == linked;
        bool modes_heard = modes && !feature_silent;
        bool up = net_paired_links_up(&hosts->paired.links, host->key);
        // Only when the link and the mode take the same way (on the LAN, or
        // in a browser: both through the beacon) does a silent mode say the
        // host is RECONNECTING: a phone's mode through the beacon may well be
        // silent while its link on the LAN is fine, and the other way round.
        bool same_way = (modes && feature_lan) || !hosts->lan;
        bool reconnecting = !up && (net_paired_links_reconnecting(&hosts->paired.links, host->key) ||
                                    (modes && same_way && feature_silent && !feature_lost));
        if (!hosts->lan)
        {
            // A browser: everything is through the beacon (REMOTE, never ONLINE).
            bool failed = net_paired_links_failed(&hosts->paired.links, host->key);
            if (up || modes_heard)
            {
                host->unreachable = false;
            }
            host->online = false;
            host->reconnecting = reconnecting && !modes_heard;
            host->remote = !host->reconnecting && (up || modes_heard || (!failed && !host->unreachable));
            continue;
        }
        host->online = up || (modes_heard && feature_lan);
        host->reconnecting = !host->online && reconnecting;
        host->remote = !host->online && !host->reconnecting &&
                       (net_paired_links_remote(&hosts->paired.links, host->key) || (modes && !feature_lan));
        if (host->online || host->remote || host->reconnecting)
        {
            host->unreachable = false;
        }
    }
}
