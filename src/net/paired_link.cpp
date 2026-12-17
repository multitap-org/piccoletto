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
// the modes' connection to the same host. That connection keeps ENet's
// default timeouts (a stream fills it and delays the acks); when the host's
// link goes down during a mode, the host is OFFLINE at once and the modes'
// connection gets NET_LINK_LOST_TIMEOUT_MS until the link is back, so a host
// that died mid-game ends the mode about a second later instead of 5-30 s.
//
// ONLINE: the host's link is up, or the modes' connection to it on the LAN
// (while its link hasn't gone down during the mode). OFFLINE within a second
// of the link no longer answering (its ENet timeout,
// NET_PAIRED_LINK_TIMEOUT_MS), and ONLINE again within a second of it coming
// back (a try every NET_PAIRED_LINK_TIMEOUT_MS + NET_PAIRED_LINK_RETRY_SECONDS
// at its last address; discovery gives a new one). REMOTE: not ONLINE, and
// the default beacon says it's registered there (asked every
// NET_PAIRED_LINKS_PRESENCE_SECONDS), or the modes' connection to it went
// through the beacon. Decided by me (check): presence asks the default beacon
// only; a host paired through another one shows REMOTE only while connected
// through it.
//
// In a browser (no LAN, no UDP: hosts.h) the same light link per paired host
// goes through the beacon (WebRTC, its signaling: NetPairedLinkWant's
// beacon), with NetHost's own pings over the data channel
// (NET_LINK_REMOTE_PING_MS, gone after NET_LINK_REMOTE_TIMEOUT_MS), so FORGET
// and a change of what it lets this phone use arrive at once there too.
// REMOTE: its link is up, or the modes' connection to it, or its first try
// hasn't ended yet (the old rule: HOME doesn't hide every button while it
// tries); OFFLINE once a try found nobody (or the link went down). A try
// every NET_PAIRED_LINK_REMOTE_RETRY_SECONDS; at most
// NET_PAIRED_LINKS_REMOTE_MAX hosts (more keep the old rule).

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
            if (hosts->paired.feature && std::memcmp(event->key, hosts->paired.feature_key, NET_KEY_SIZE) == 0)
            {
                hosts->paired.lost = false;
            }
            break;
        case NetPairedLinkEventType::down:
            SDL_Log("Network: %s stopped answering (paired link closed)", name);
            if (hosts->paired.feature && std::memcmp(event->key, hosts->paired.feature_key, NET_KEY_SIZE) == 0)
            {
                hosts->paired.lost = true;   // during a mode: OFFLINE now, the mode follows (paired_link_update)
            }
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

// The modes' connection during a mode whose host's link went down: it gives
// up after NET_LINK_LOST_TIMEOUT_MS unanswered (NET_LINK_REMOTE_TIMEOUT_MS
// over WebRTC); the defaults again once the link is back (a healthy stream
// would trip a short timeout).
static void shorten_modes_connection(Hosts* hosts, bool shorten)
{
    if (hosts->paired.shortened == shorten)
    {
        return;
    }
    hosts->paired.shortened = shorten;
    if (shorten)
    {
        // WebRTC (a browser): NetHost's own pings, at the WebRTC link's pace.
        bool rtc = hosts->net.client.via_signal;
        uint32_t ping_ms = rtc ? NET_LINK_REMOTE_PING_MS : NET_LINK_PING_MS;
        uint32_t timeout_ms = rtc ? NET_LINK_REMOTE_TIMEOUT_MS : NET_LINK_LOST_TIMEOUT_MS;
        SDL_Log("Network: the host's paired link is down during the mode: its connection gives up after %u ms",
                static_cast<unsigned>(timeout_ms));
        net_client_set_connection_timeout(&hosts->net.client, ping_ms, timeout_ms);
    }
    else
    {
        net_client_set_connection_timeout(&hosts->net.client, 0, 0);
    }
}

// Every frame (hosts_update, under the connection's lock, after the device
// file was followed): the hosts to hold, what the links said, and each host's
// ONLINE / REMOTE.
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
    if (!feature || !hosts->paired.feature ||
        std::memcmp(hosts->paired.feature_key, hosts->known.list[static_cast<size_t>(linked)].key, NET_KEY_SIZE) != 0)
    {
        // No mode, or a new one: nothing lost yet (a new connection starts
        // with ENet's defaults).
        hosts->paired.lost = false;
        hosts->paired.shortened = false;
    }
    hosts->paired.feature = feature;
    if (feature)
    {
        std::memcpy(hosts->paired.feature_key, hosts->known.list[static_cast<size_t>(linked)].key, NET_KEY_SIZE);
    }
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
    // Only when the link and the mode take the same way: on the LAN, or in a
    // browser (both through the beacon). A phone's mode through the beacon
    // may well be up while the host left the LAN (its link with it).
    bool lost = (feature_lan || !hosts->lan) && hosts->paired.lost;
    if (feature)
    {
        shorten_modes_connection(hosts, lost);
    }
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        KnownHost* host = &hosts->known.list[i];
        bool modes = feature && static_cast<int32_t>(i) == linked;
        bool up = net_paired_links_up(&hosts->paired.links, host->key);
        if (!hosts->lan)
        {
            // A browser: everything is through the beacon (REMOTE, never ONLINE).
            bool failed = net_paired_links_failed(&hosts->paired.links, host->key);
            if (up || (modes && !lost))
            {
                host->unreachable = false;
            }
            host->online = false;
            host->remote = up || (modes && !lost) || (!failed && !host->unreachable);
            continue;
        }
        host->online = up || (modes && feature_lan && !lost);
        host->remote = !host->online && (net_paired_links_remote(&hosts->paired.links, host->key) ||
                                         (modes && !feature_lan));
        if (host->online || host->remote)
        {
            host->unreachable = false;
        }
    }
}
