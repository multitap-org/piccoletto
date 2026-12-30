// A guest link: the host at HOSTS_GUEST for one visit.

#include "guest_link.h"

#include "host_link.h"
#include "net_access.h"   // NET_ACCESS_ASK_SECONDS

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
    public_room_lookup_stop(&hosts->guest.lookup);
    net_guest_link_wipe(&hosts->guest.link);
    hosts->guest.set = false;
}

// `beacon`: "" = the default one, as a paired host's.
static void set_guest(Hosts* hosts, const NetGuestLink* link, const char* beacon)
{
    hosts_clear_guest(hosts);
    HostsGuest* guest = &hosts->guest;
    guest->link = *link;
    guest->beacon = std::strcmp(beacon, NET_BEACON_DEFAULT_SERVER) == 0 ? "" : beacon;
    guest->host = KnownHost{};
    guest->host.name = "GUEST";
    guest->host.internet = true;
    guest->host.granted = NET_CAP_GAMEPAD | NET_CAP_STREAM;   // remote play, never more
    guest->host.beacon = guest->beacon;
    guest->level = NetGuestLevel::watch;
    guest->port = NET_GUEST_NO_PORT;
    guest->is_public = false;
    guest->asking_since = -1.0;
    guest->set = true;
}

static void set_public(HostsGuest* guest, const BeaconRoomRecord* room)
{
    guest->is_public = true;
    std::memcpy(guest->host_check, room->info.host_check, sizeof(guest->host_check));
    guest->host.name = room->name;   // (what the beacon calls the host: its device's name isn't told)
}

bool hosts_set_guest_room(Hosts* hosts, const char* beacon, const BeaconRoomRecord* room)
{
    NetGuestLink link;
    if (!net_guest_link_from_token(room->token, &link))
    {
        return false;
    }
    set_guest(hosts, &link, beacon);
    net_guest_link_wipe(&link);
    set_public(&hosts->guest, room);
    SDL_Log("Network: a public room, %s (room %s)", room->name, hosts->guest.link.room);
    return true;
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
    set_guest(hosts, &link, beacon);
    net_guest_link_wipe(&link);
    if (hosts->ok)
    {
        const char* asked = hosts->guest.beacon.empty() ? NET_BEACON_DEFAULT_SERVER : hosts->guest.beacon.c_str();
        public_room_lookup_start(&hosts->guest.lookup, asked, hosts->guest.link.token, hosts->settings_folder.c_str(), net_seconds());
    }
    SDL_Log("Network: a guest link (room %s)", hosts->guest.link.room);
    return true;
}

// A guest's port at the host (or none: it watches): true when the message was that.
bool guest_link_message(Hosts* hosts, const NetClientEvent* event)
{
    uint8_t guest_port = NET_GUEST_NO_PORT;
    if (event->size > 0 && net_guest_read_port(event->data, event->size, &guest_port))
    {
        if (guest_port != hosts->guest.port)
        {
            SDL_Log("Network: as a guest, %s", guest_port == NET_GUEST_NO_PORT ? "no port (watching)" : "on a port");
        }
        hosts->guest.port = guest_port;
        hosts->ports.pad_port = guest_port == NET_GUEST_NO_PORT ? static_cast<int8_t>(-1) : static_cast<int8_t>(guest_port);
        hosts->ports.controllers_known = true;
        hosts->ports.report_fresh = hosts->ports.report_fresh || hosts->ports.pad_sent;   // sent once the host had our pad
        return true;
    }
    return false;
}

// Every frame, before the connection's: a link that was opened is a public
// room's or it isn't, and how long the host's user has been asked.
void guest_link_update(Hosts* hosts, double now)
{
    HostsGuest* guest = &hosts->guest;
    BeaconRoomRecord room;
    PublicRoomLookupResult found = public_room_lookup_update(&guest->lookup, net_seconds(), &room);
    if (found == PublicRoomLookupResult::found)
    {
        SDL_Log("Network: the guest link is a public room's, %s", room.name);
        set_public(guest, &room);
    }
    else if (found == PublicRoomLookupResult::not_found)
    {
        SDL_Log("Network: the guest link isn't on its beacon's public list: joined as a private one");
    }
    bool waiting = guest->set && hosts->link.linked == HOSTS_GUEST && hosts->link.status == LinkStatus::connecting &&
                   !hosts->link.connect_pending && hosts->net.client.state == NetClientState::waiting;
    if (!waiting)
    {
        guest->asking_since = -1.0;
    }
    else if (guest->asking_since < 0.0)
    {
        guest->asking_since = now;
    }
}

bool hosts_guest_asking(const Hosts* hosts, double now, uint32_t* seconds_left)
{
    // Every guest waits a moment for its welcome; only the host's user takes longer.
    constexpr double ASKING_SHOWN_SECONDS = 0.7;
    *seconds_left = 0;
    double asked = hosts->guest.asking_since < 0.0 ? 0.0 : now - hosts->guest.asking_since;
    if (asked < ASKING_SHOWN_SECONDS)
    {
        return false;
    }
    double left = NET_ACCESS_ASK_SECONDS - asked;
    *seconds_left = left > 0.0 ? static_cast<uint32_t>(left) + 1u : 0u;
    return true;
}
