// Hosts found on the LAN: asking, what answered, and the ones PAIR can list.

#include "discovery.h"

#include "known_hosts.h"

// --- Asking and what answered -----------------------------------------------

// The paired host whose last address is `address`, or -1.
static int32_t known_at(const Hosts* hosts, NetAddress address)
{
    int32_t index = -1;
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        if (known_hosts_same_address(hosts->known.list[i].address, address))
        {
            index = static_cast<int32_t>(i);
        }
    }
    return index;
}

// The found list matched again against the paired one, after that changed
// (rebuilt: a pairing, FORGET, a host unpairing us; or a host's address
// learnt): a paired host still answering stays paired and online now, not
// unpaired and offline (and offered for pairing) until its next reply.
void discovery_match_known(Hosts* hosts)
{
    for (int32_t i = 0; i < hosts->found.count; i++)
    {
        FoundHost* found = &hosts->found.list[i];
        found->known = known_at(hosts, found->address);
        if (found->known >= 0)
        {
            hosts->known.list[static_cast<size_t>(found->known)].online = true;
            hosts->known.list[static_cast<size_t>(found->known)].unreachable = false;
        }
    }
}

// A discovery reply: the host's listening address is the sender's IP with
// the port it announces.
static void on_discovered(Hosts* hosts, const NetEvent* event, double now)
{
    NetAddress address = event->address;
    address.port = event->discovered.port;
    FoundHost* found = nullptr;
    for (int32_t i = 0; i < hosts->found.count; i++)
    {
        if (known_hosts_same_address(hosts->found.list[i].address, address))
        {
            found = &hosts->found.list[i];
        }
    }
    if (found == nullptr)
    {
        if (hosts->found.count >= HOSTS_MAX_FOUND)
        {
            return;
        }
        found = &hosts->found.list[hosts->found.count];
        hosts->found.count++;
        *found = FoundHost{};
        found->address = address;
    }
    std::snprintf(found->name, sizeof(found->name), "%s", event->discovered.name);
    found->offers_known = event->discovered.version >= 2;
    found->offers = event->discovered.offers;
    NetAppKind kind = NetAppKind::piccolo;
    found->kind = event->discovered.kind < NET_APP_KIND_COUNT ? static_cast<NetAppKind>(event->discovered.kind) : kind;
    found->seen_at = now;
    found->known = known_at(hosts, address);
}

void discovery_send(Hosts* hosts, double now)
{
    if (!hosts->lan)
    {
        return;
    }
    if (now >= hosts->found.next_discovery)
    {
        hosts->found.next_discovery = now + DISCOVERY_SECONDS;
        net_host_discover_devices(&hosts->found.discovery);   // piccolo's port and piccolino's
        for (size_t i = 0; i < hosts->known.list.size(); i++)
        {
            if (hosts->known.list[i].address.port != 0)
            {
                net_host_discover_at(&hosts->found.discovery, hosts->known.list[i].address);
            }
        }
    }
    NetEvent event;
    while (net_host_poll(&hosts->found.discovery, &event))
    {
        if (event.type == NetEventType::discovered)
        {
            on_discovered(hosts, &event, now);
        }
    }
    // Drop the ones that stopped answering; the rest say who's online.
    int32_t kept = 0;
    for (int32_t i = 0; i < hosts->found.count; i++)
    {
        if (now - hosts->found.list[i].seen_at <= FOUND_SECONDS)
        {
            hosts->found.list[kept] = hosts->found.list[i];
            kept++;
        }
    }
    hosts->found.count = kept;
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        hosts->known.list[i].online = false;
    }
    for (int32_t i = 0; i < hosts->found.count; i++)
    {
        int32_t known = hosts->found.list[i].known;
        if (known >= 0 && known < static_cast<int32_t>(hosts->known.list.size()))
        {
            hosts->known.list[static_cast<size_t>(known)].online = true;
            hosts->known.list[static_cast<size_t>(known)].unreachable = false;
        }
    }
}

// --- The ones that can be paired --------------------------------------------

// Found, not paired, and offering something this phone uses (an old device
// that doesn't say what it offers is listed too).
static bool pairable(const Hosts* hosts, const FoundHost* found)
{
    return found->known < 0 && (!found->offers_known || (found->offers & hosts->device_info.uses) != 0);
}

int32_t hosts_unpaired_count(const Hosts* hosts)
{
    int32_t count = 0;
    for (int32_t i = 0; i < hosts->found.count; i++)
    {
        count += pairable(hosts, &hosts->found.list[i]) ? 1 : 0;
    }
    return count;
}

const FoundHost* hosts_unpaired(const Hosts* hosts, int32_t index)
{
    for (int32_t i = 0; i < hosts->found.count; i++)
    {
        if (!pairable(hosts, &hosts->found.list[i]))
        {
            continue;
        }
        if (index == 0)
        {
            return &hosts->found.list[i];
        }
        index--;
    }
    return nullptr;
}
