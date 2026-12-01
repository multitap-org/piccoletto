// A guest link: the host at HOSTS_GUEST for one visit.

#include "hosts_parts.h"
#include "host_link.h"

bool hosts_guest_is(const Hosts* hosts, const char* text)
{
    NetGuestLink link;
    char beacon[NET_GUEST_MAX_BEACON];
    if (!hosts->guest.set || !net_guest_link_parse(text, &link, beacon, sizeof(beacon)))
    {
        return false;
    }
    bool same = std::strcmp(link.token, hosts->guest.link.token) == 0;
    net_guest_link_wipe(&link);
    return same;
}

void hosts_clear_guest(Hosts* hosts)
{
    if (!hosts->guest.set)
    {
        return;
    }
    if (hosts->link.linked == HOSTS_GUEST)
    {
        hosts_disconnect(hosts);
    }
    net_guest_link_wipe(&hosts->guest.link);
    hosts->guest.set = false;
}

bool hosts_set_guest(Hosts* hosts, const char* text)
{
    NetGuestLink link;
    char beacon[NET_GUEST_MAX_BEACON];
    if (!net_guest_link_parse(text, &link, beacon, sizeof(beacon)))
    {
        return false;
    }
    if (hosts->guest.set && std::strcmp(link.token, hosts->guest.link.token) == 0)
    {
        net_guest_link_wipe(&link);
        return true;   // the same link again (the page reloaded, a second tap)
    }
    hosts_clear_guest(hosts);
    hosts->guest.link = link;
    net_guest_link_wipe(&link);
    // The default beacon is named "" like a paired host's.
    hosts->guest.beacon = std::strcmp(beacon, NET_BEACON_DEFAULT_SERVER) == 0 ? "" : beacon;
    hosts->guest.host = KnownHost{};
    hosts->guest.host.name = "GUEST";
    hosts->guest.host.internet = true;
    hosts->guest.host.granted = NET_CAP_GAMEPAD | NET_CAP_STREAM;   // remote play, never more
    hosts->guest.host.beacon = hosts->guest.beacon;
    hosts->guest.level = NetGuestLevel::watch;
    hosts->guest.port = NET_GUEST_NO_PORT;
    hosts->guest.set = true;
    SDL_Log("Network: a guest link (room %s)", hosts->guest.link.room);
    return true;
}
