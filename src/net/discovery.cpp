// Hosts found on the LAN: asking, what answered, and the ones PAIR can list.
// The list itself is multitap-net's (NetDiscoveryList, as piccolo's link):
// kept by listening address, a paired host recognised by its key id.

#include "discovery.h"

#include "known_hosts.h"

// --- Asking and what answered -----------------------------------------------

// The found list matched again against the paired one, after that changed
// (rebuilt: a pairing, FORGET, a host unpairing us; or a host's address
// learnt), and after every step of the list: each found device's `paired`
// mark from the client's paired list, and each paired host's address where
// it answers (by its key, wherever DHCP put it: that address is the one its
// paired link and the modes connect to now). ONLINE is its paired link's
// (paired_link.cpp), not discovery's: a host that answers discovery may not
// let us in, and one that left keeps its place in the list for
// NET_DISCOVERY_LIST_GONE_SECONDS.
void discovery_match_known(Hosts* hosts)
{
    net_discovery_list_mark_paired(&hosts->found.list, &hosts->net.client.paired.trust);
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        KnownHost* host = &hosts->known.list[i];
        int32_t found = net_discovery_list_find_key(&hosts->found.list, host->key);
        if (found >= 0)
        {
            host->address = hosts->found.list.found[static_cast<size_t>(found)].address;
            host->unreachable = false;
        }
    }
}

// One step of the list (piccolo's numbers: the LAN asked every 3 s, a device
// gone after 10 s). Each time it asks, the paired hosts' last addresses are
// asked too (a host on another subnet the broadcast doesn't reach).
void discovery_send(Hosts* hosts, double now)
{
    if (!hosts->lan)
    {
        return;
    }
    if (net_discovery_list_update(&hosts->found.list, &hosts->found.discovery, now))
    {
        for (size_t i = 0; i < hosts->known.list.size(); i++)
        {
            if (hosts->known.list[i].address.port != 0)
            {
                net_host_discover_at(&hosts->found.discovery, hosts->known.list[i].address);
            }
        }
    }
    discovery_match_known(hosts);
}

// --- PAIR A DEVICE's list -----------------------------------------------------

// Found and offering something this phone uses (an old device that doesn't
// say what it offers is listed too): PAIR A DEVICE lists it, paired or not.
// Never another piccoletto (Andrés, 2026-12-17: piccolettos filter each other
// out; one offers nothing anyway, this says it outright).
static bool listed(const Hosts* hosts, const NetFoundDevice* found)
{
    if (found->kind == NetAppKind::piccoletto)
    {
        return false;
    }
    return !found->offers_known || (found->offers & hosts->device_info.uses) != 0;
}

// Listed and not paired yet: what can be paired (and what HOME's "+" counts).
static bool pairable(const Hosts* hosts, const NetFoundDevice* found)
{
    return !found->paired && listed(hosts, found);
}

int32_t hosts_listed_count(const Hosts* hosts)
{
    int32_t count = 0;
    for (uint32_t i = 0; i < hosts->found.list.count; i++)
    {
        count += listed(hosts, &hosts->found.list.found[i]) ? 1 : 0;
    }
    return count;
}

const NetFoundDevice* hosts_listed(const Hosts* hosts, int32_t index)
{
    for (uint32_t i = 0; i < hosts->found.list.count; i++)
    {
        if (!listed(hosts, &hosts->found.list.found[i]))
        {
            continue;
        }
        if (index == 0)
        {
            return &hosts->found.list.found[i];
        }
        index--;
    }
    return nullptr;
}

int32_t hosts_unpaired_count(const Hosts* hosts)
{
    int32_t count = 0;
    for (uint32_t i = 0; i < hosts->found.list.count; i++)
    {
        count += pairable(hosts, &hosts->found.list.found[i]) ? 1 : 0;
    }
    return count;
}

const NetFoundDevice* hosts_unpaired(const Hosts* hosts, int32_t index)
{
    for (uint32_t i = 0; i < hosts->found.list.count; i++)
    {
        if (!pairable(hosts, &hosts->found.list.found[i]))
        {
            continue;
        }
        if (index == 0)
        {
            return &hosts->found.list.found[i];
        }
        index--;
    }
    return nullptr;
}
