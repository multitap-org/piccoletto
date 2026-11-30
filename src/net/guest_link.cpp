// A guest link: the host at HOSTS_GUEST for one visit.

#include "hosts_parts.h"
#include "host_link.h"

bool hosts_guest_is(const Hosts* hosts, const char* text)
{
    NetGuestLink link;
    char beacon[NET_GUEST_MAX_BEACON];
    if (!hosts->has_guest || !net_guest_link_parse(text, &link, beacon, sizeof(beacon)))
    {
        return false;
    }
    bool same = std::strcmp(link.token, hosts->guest_link.token) == 0;
    net_guest_link_wipe(&link);
    return same;
}

void hosts_clear_guest(Hosts* hosts)
{
    if (!hosts->has_guest)
    {
        return;
    }
    if (hosts->linked == HOSTS_GUEST)
    {
        hosts_disconnect(hosts);
    }
    net_guest_link_wipe(&hosts->guest_link);
    hosts->has_guest = false;
}

bool hosts_set_guest(Hosts* hosts, const char* text)
{
    NetGuestLink link;
    char beacon[NET_GUEST_MAX_BEACON];
    if (!net_guest_link_parse(text, &link, beacon, sizeof(beacon)))
    {
        return false;
    }
    if (hosts->has_guest && std::strcmp(link.token, hosts->guest_link.token) == 0)
    {
        net_guest_link_wipe(&link);
        return true;   // the same link again (the page reloaded, a second tap)
    }
    hosts_clear_guest(hosts);
    hosts->guest_link = link;
    net_guest_link_wipe(&link);
    // The default beacon is named "" like a paired host's.
    hosts->guest_beacon = std::strcmp(beacon, NET_BEACON_DEFAULT_SERVER) == 0 ? "" : beacon;
    hosts->guest_host = KnownHost{};
    hosts->guest_host.name = "GUEST";
    hosts->guest_host.internet = true;
    hosts->guest_host.granted = NET_CAP_GAMEPAD | NET_CAP_STREAM;   // remote play, never more
    hosts->guest_host.beacon = hosts->guest_beacon;
    hosts->guest_level = NetGuestLevel::watch;
    hosts->guest_port = NET_GUEST_NO_PORT;
    hosts->has_guest = true;
    SDL_Log("Network: a guest link (room %s)", hosts->guest_link.room);
    return true;
}
