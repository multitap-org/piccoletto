// The paired hosts: the list the screens show (Hosts::known, a mirror of the
// client's trust list, which also keeps each one's address and beacon) and
// what hosts.cfg keeps of each by its key (how it was last reached, speeds).

#include "known_hosts.h"

#include "discovery.h"
#include "host_link.h"

// --- hosts.cfg --------------------------------------------------------------

// hosts.cfg: the last host connected to (its section's name).
constexpr const char* LAST_SECTION = "last";

static std::string key_section(const uint8_t* key)
{
    char hex[2 * NET_KEY_SIZE + 1];
    host_bytes_to_hex(key, NET_KEY_SIZE, hex, sizeof(hex));
    return std::string("host:") + hex;
}

bool known_hosts_same_address(NetAddress a, NetAddress b)
{
    return net_address_equal(a, b);   // (IPv4 or IPv6)
}

// What the paired list (net_devices.cfg: its last LAN address and beacon,
// which the client fills when a connection is ready) and hosts.cfg (how it
// was last reached, its speeds) say about a host.
static void read_info(const Hosts* hosts, const NetTrustedDevice* device, KnownHost* host)
{
    host->address = device->address;
    host->beacon = device->beacon;
    std::string section = key_section(host->key);
    const char* internet = settings_file_get(&hosts->known.info, section.c_str(), "internet");
    host->internet = internet != nullptr && std::strcmp(internet, "true") == 0;
    const char* down = settings_file_get(&hosts->known.info, section.c_str(), "down_kbps");
    const char* up = settings_file_get(&hosts->known.info, section.c_str(), "up_kbps");
    host->down_kbps = down != nullptr ? static_cast<uint32_t>(std::strtoul(down, nullptr, 10)) : 0;
    host->up_kbps = up != nullptr ? static_cast<uint32_t>(std::strtoul(up, nullptr, 10)) : 0;
    // A half test (one direction measured nothing; older builds saved it)
    // is no data: HOME shows no speed line, never "0.0 MBPS".
    if (host->down_kbps == 0 || host->up_kbps == 0)
    {
        host->down_kbps = 0;
        host->up_kbps = 0;
    }
}

// hosts.cfg, unless it was there and could not be read (its hosts' addresses
// and speeds are not known this run; saving would drop them).
static void save_info(Hosts* hosts)
{
    if (!hosts->known.info_unreadable)
    {
        settings_file_save(&hosts->known.info, hosts->known.info_path.c_str(), "piccoletto's paired hosts: last address, beacon and speed");
    }
}

void known_hosts_write_info(Hosts* hosts, const KnownHost* host)
{
    // (The address and the beacon are the paired list's: the client writes
    // them there, net_devices.cfg.)
    std::string section = key_section(host->key);
    settings_file_remove(&hosts->known.info, section.c_str(), "access");   // (before 2026-11-25: in net_devices.cfg now)
    settings_file_set(&hosts->known.info, section.c_str(), "internet", host->internet ? "true" : "false");
    if (host->down_kbps > 0 || host->up_kbps > 0)
    {
        char kbps[16];
        std::snprintf(kbps, sizeof(kbps), "%u", static_cast<unsigned>(host->down_kbps));
        settings_file_set(&hosts->known.info, section.c_str(), "down_kbps", kbps);
        std::snprintf(kbps, sizeof(kbps), "%u", static_cast<unsigned>(host->up_kbps));
        settings_file_set(&hosts->known.info, section.c_str(), "up_kbps", kbps);
    }
    save_info(hosts);
}

// The last host connected to, for HOME at the next start.
void known_hosts_set_last(Hosts* hosts, const KnownHost* host)
{
    std::string section = key_section(host->key);
    const char* last = settings_file_get(&hosts->known.info, LAST_SECTION, "host");
    if (last != nullptr && section == last)
    {
        return;
    }
    settings_file_set(&hosts->known.info, LAST_SECTION, "host", section.c_str());
    save_info(hosts);
}

// Once: before 2026-11-30 hosts.cfg kept each host's last address, port and
// beacon; they are the paired list's now (multitap-net's net_devices.cfg,
// as piccolo's). Each host's are copied into its record under the file's
// lock (never over what the record already has: the client's are newer),
// then taken out of hosts.cfg. A paired list or a hosts.cfg that can't be
// read waits for a start where both read.
void known_hosts_move_reach(Hosts* hosts, const char* trust_path)
{
    if (hosts->known.info_unreadable)
    {
        return;
    }
    net_trust_file_lock();
    NetTrust trust;
    bool loaded = net_trust_load(&trust, trust_path);
    std::vector<std::string> moved;
    for (size_t i = 0; loaded && i < trust.devices.size(); i++)
    {
        NetTrustedDevice* device = &trust.devices[i];
        std::string section = key_section(device->key);
        const char* address = settings_file_get(&hosts->known.info, section.c_str(), "address");
        const char* port = settings_file_get(&hosts->known.info, section.c_str(), "port");
        const char* beacon = settings_file_get(&hosts->known.info, section.c_str(), "beacon");
        if (address == nullptr && port == nullptr && beacon == nullptr)
        {
            continue;
        }
        long number = port != nullptr ? std::strtol(port, nullptr, 10) : 0;
        NetAddress parsed;
        if (device->address.port == 0 && address != nullptr && number > 0 && number <= 65535 &&
            net_address_from_text(address, static_cast<uint16_t>(number), &parsed))
        {
            device->address = parsed;
        }
        if (device->beacon.empty() && beacon != nullptr)
        {
            device->beacon = beacon;
        }
        moved.push_back(section);
    }
    bool saved = !moved.empty() && net_trust_save(&trust, trust_path);
    net_trust_file_unlock();
    if (!saved)
    {
        return;
    }
    const char* const KEYS[] = {"address", "port", "beacon"};
    for (size_t i = 0; i < moved.size(); i++)
    {
        for (size_t k = 0; k < sizeof(KEYS) / sizeof(KEYS[0]); k++)
        {
            settings_file_remove(&hosts->known.info, moved[i].c_str(), KEYS[k]);
        }
    }
    save_info(hosts);
    SDL_Log("hosts.cfg: %u host(s)' address and beacon moved to the paired list", static_cast<unsigned>(moved.size()));
}

// Drops a host from what hosts.cfg keeps (after the client's trust list lost
// it: net_client_unpair, or the host unpaired us).
void known_hosts_forget_info(Hosts* hosts, const uint8_t* key)
{
    std::string section = key_section(key);
    const char* const KEYS[] = {"address", "port", "access", "beacon", "internet", "down_kbps", "up_kbps"};
    for (size_t i = 0; i < sizeof(KEYS) / sizeof(KEYS[0]); i++)
    {
        settings_file_remove(&hosts->known.info, section.c_str(), KEYS[i]);
    }
    const char* last = settings_file_get(&hosts->known.info, LAST_SECTION, "host");
    if (last != nullptr && section == last)
    {
        settings_file_remove(&hosts->known.info, LAST_SECTION, "host");
    }
    save_info(hosts);
}

// --- The list ---------------------------------------------------------------

bool hosts_over_internet(const Hosts* hosts, const KnownHost* host)
{
    if (hosts->paired.running)
    {
        return host->remote;   // the beacon said so, or the modes' connection went through it
    }
    return hosts->ok && !host->unreachable;   // a browser: until a try finds nobody
}

static int lower(char c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : static_cast<unsigned char>(c);
}

// Before 0, the same 0, after: by letters whatever their case (other bytes as they are).
static int compare_names(const char* a, const char* b)
{
    while (*a != '\0' && lower(*a) == lower(*b))
    {
        a++;
        b++;
    }
    return lower(*a) - lower(*b);
}

int32_t hosts_by_name(const Hosts* hosts, int32_t* order, int32_t most)
{
    int32_t count = 0;
    for (size_t i = 0; i < hosts->known.list.size() && count < most; i++)
    {
        // An insertion sort: a handful of hosts; the same name keeps the list's order.
        int32_t at = count;
        while (at > 0 && compare_names(hosts->known.list[i].name.c_str(),
                                       hosts->known.list[static_cast<size_t>(order[at - 1])].name.c_str()) < 0)
        {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = static_cast<int32_t>(i);
        count++;
    }
    return count;
}

int32_t hosts_first_shown(const Hosts* hosts)
{
    const char* last = settings_file_get(&hosts->known.info, LAST_SECTION, "host");
    int32_t first = 0;
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        const KnownHost* host = &hosts->known.list[i];
        if (last != nullptr && key_section(host->key) == last)
        {
            return static_cast<int32_t>(i);
        }
        if (compare_names(host->name.c_str(), hosts->known.list[static_cast<size_t>(first)].name.c_str()) < 0)
        {
            first = static_cast<int32_t>(i);
        }
    }
    return first;
}

// The known list from the client's trusted hosts (after loading, pairing, forgetting).
void known_hosts_rebuild(Hosts* hosts)
{
    hosts->known.list.clear();
    for (size_t i = 0; i < hosts->net.client.paired.trust.devices.size(); i++)
    {
        const NetTrustedDevice* device = &hosts->net.client.paired.trust.devices[i];
        KnownHost host;
        std::memcpy(host.key, device->key, NET_KEY_SIZE);
        host.name = device->name;
        host.kind = device->kind;
        host.granted = device->granted;
        read_info(hosts, device, &host);
        // Before 2026-11-25 hosts.cfg kept the host's access level: what it
        // covered, until the host's next welcome says.
        const char* access = settings_file_get(&hosts->known.info, key_section(device->key).c_str(), "access");
        NetCaps old = 0;
        if (host.granted == 0 && access != nullptr && net_caps_from_level(access, &old))
        {
            host.granted = old;
        }
        hosts->known.list.push_back(host);
    }
    hosts->known.generation = hosts->net.client.paired.generation;
    discovery_match_known(hosts);
}

// The place of the one host that left, when the device file is the list
// with exactly one host taken out (FORGET's connection ended, the host's
// own unpairing); -1 for any other change.
static int32_t removed_place(const Hosts* hosts)
{
    const std::vector<NetTrustedDevice>* devices = &hosts->net.client.paired.trust.devices;
    if (hosts->known.list.size() != devices->size() + 1)
    {
        return -1;
    }
    int32_t removed = -1;
    for (size_t i = 0, j = 0; i < hosts->known.list.size(); i++)
    {
        bool same = j < devices->size() && std::memcmp((*devices)[j].key, hosts->known.list[i].key, NET_KEY_SIZE) == 0;
        if (same)
        {
            j++;
        }
        else if (removed < 0)
        {
            removed = static_cast<int32_t>(i);
        }
        else
        {
            return -1;   // a second difference: not one removal
        }
    }
    return removed;
}

// After the device file changed: the same devices in the same order get
// their names and grants refreshed in place (what only this run knows, as
// `measured` and `online`, stays); otherwise the list is built again (when
// `may_rebuild`: no connection is running that holds an index into it).
void known_hosts_refresh(Hosts* hosts, bool may_rebuild)
{
    const std::vector<NetTrustedDevice>* devices = &hosts->net.client.paired.trust.devices;
    bool same = devices->size() == hosts->known.list.size();
    for (size_t i = 0; same && i < devices->size(); i++)
    {
        same = std::memcmp((*devices)[i].key, hosts->known.list[i].key, NET_KEY_SIZE) == 0;
    }
    if (!same && !may_rebuild)
    {
        return;   // later
    }
    if (!same)
    {
        // One host left: whatever holds a host by its place follows
        // (known_hosts_removed), as when it leaves through us.
        int32_t removed = removed_place(hosts);
        known_hosts_rebuild(hosts);
        if (removed >= 0)
        {
            known_hosts_removed(hosts, removed);
        }
        return;
    }
    for (size_t i = 0; i < devices->size(); i++)
    {
        const NetTrustedDevice* device = &(*devices)[i];
        KnownHost* host = &hosts->known.list[i];
        host->name = device->name;
        host->kind = device->kind;
        // How to reach it, as the client last wrote it (a LAN address
        // discovery found since stays: discovery_match_known).
        host->beacon = device->beacon;
        if (device->address.port != 0 && !host->online)
        {
            host->address = device->address;
        }
        // (Nothing in the record yet, and an old hosts.cfg level: that stands in.)
        bool old_level = settings_file_get(&hosts->known.info, key_section(device->key).c_str(), "access") != nullptr;
        if (device->granted != 0 || !old_level)
        {
            host->granted = device->granted;
        }
    }
    hosts->known.generation = hosts->net.client.paired.generation;
}

// Where a host held by its place in the list is once the one at `removed` left.
static int32_t place_after_removal(int32_t held, int32_t removed)
{
    if (held == removed)
    {
        return -1;
    }
    return held > removed ? held - 1 : held;   // (-1 and HOSTS_GUEST stay)
}

// The host at `removed` left the list (FORGET, or it unpaired us) and the
// hosts after it moved up: whatever holds a host by its place follows it. A
// connection to the host that left is closed; a connection running to
// another and a speed test's host stay on their own host.
void known_hosts_removed(Hosts* hosts, int32_t removed)
{
    if (hosts->link.linked == removed)
    {
        hosts_disconnect(hosts);
    }
    hosts->link.linked = place_after_removal(hosts->link.linked, removed);
}
