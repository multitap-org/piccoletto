// Pairing from this phone: PAIR A DEVICE on the LAN, ENTER A CODE through a
// beacon, and GENERATE PAIRING CODE (a listener of its own while the code is
// up).

#include "pairing.h"

#include "beacon_lookup.h"
#include "host_link.h"

// --- PAIR A DEVICE and ENTER A CODE -----------------------------------------

// A pairing started: PAIR follows it in hosts->pair.
static void start_pairing(Hosts* hosts)
{
    hosts->pair = PairStatus::busy;
    hosts->paired_index = -1;
    hosts->pair_code_needed = false;
    hosts->pair_retry = false;
    hosts->pair_host = NetDeviceInfo{};
    hosts->refusal = NetClientRefusal::none;
    hosts->refusal_still_known = false;
}

static bool pair_locked(Hosts* hosts, NetAddress address)
{
    if (!hosts->ok || client_busy(hosts))
    {
        return false;
    }
    if (!net_client_connect(&hosts->net.client, address, true))
    {
        return false;
    }
    start_pairing(hosts);
    hosts->connecting_to = address;
    hosts->pair_beacon.clear();
    return true;
}

static bool pair_enter_locked(Hosts* hosts, const char* code)
{
    if (hosts->pair != PairStatus::busy || !hosts->pair_code_needed || code == nullptr ||
        !net_client_enter_code(&hosts->net.client, code))
    {
        return false;
    }
    hosts->pair_code_needed = false;
    return true;
}

static bool pair_internet_locked(Hosts* hosts, const char* code, const char* beacon)
{
    if (!hosts->ok || client_busy(hosts) || code == nullptr || !net_pair_code_valid(code))
    {
        return false;
    }
    std::string name = beacon != nullptr ? beacon : "";
    use_beacon(hosts, name);
    if (hosts->lan)
    {
        // Its addresses first (hosts_update pairs once they're found).
        if (!resolve_start(hosts, name))
        {
            return false;
        }
        hosts->resolve.pairing = true;
        std::snprintf(hosts->resolve.code, sizeof(hosts->resolve.code), "%s", code);
    }
    else if (!net_client_pair_beacon(&hosts->net.client, nullptr, 0, code))
    {
        return false;
    }
    start_pairing(hosts);
    hosts->connecting_to = NetAddress{};
    hosts->pair_beacon = name;
    return true;
}

bool hosts_pair(Hosts* hosts, NetAddress address)
{
    net_client_service_lock(&hosts->net);
    bool started = pair_locked(hosts, address);
    net_client_service_unlock(&hosts->net);
    return started;
}

bool hosts_pair_enter(Hosts* hosts, const char* code)
{
    net_client_service_lock(&hosts->net);
    bool entered = pair_enter_locked(hosts, code);
    net_client_service_unlock(&hosts->net);
    return entered;
}

bool hosts_pair_internet(Hosts* hosts, const char* code, const char* beacon)
{
    net_client_service_lock(&hosts->net);
    bool started = pair_internet_locked(hosts, code, beacon);
    net_client_service_unlock(&hosts->net);
    return started;
}

// --- A pair link ------------------------------------------------------------

bool hosts_link_beacon(const char* text, std::string* beacon)
{
    uint8_t key[NET_KEY_SIZE];
    return text != nullptr && std::strchr(text, '#') != nullptr && net_pair_link_parse(text, key, beacon);
}

// --- GENERATE PAIRING CODE --------------------------------------------------

// GENERATE PAIRING CODE's listener: what happened to the code shown. A
// device that typed it is paired (saved by the listener in the shared device
// file; `known` follows); what it lets us use comes once its user ticked
// (its DONE), and the listener stops then. A device asking without our code
// (a LAN request) is refused: piccoletto offers nothing to grant.
void code_update(Hosts* hosts)
{
    if (!hosts->code_running)
    {
        return;
    }
    bool done = false;
    NetAccessEvent event;
    while (net_service_next(&hosts->code_service, &event))
    {
        switch (event.type)
        {
        case NetAccessEventType::paired:
            hosts->code = CodeStatus::chosen;
            hosts->code_host = event.info.name;
            hosts->code_kind = event.info.kind;
            net_service_lock(&hosts->code_service);
            if (event.device >= 0 &&
                static_cast<size_t>(event.device) < hosts->code_service.access.trust.devices.size())
            {
                std::memcpy(hosts->code_key, hosts->code_service.access.trust.devices[static_cast<size_t>(event.device)].key,
                            NET_KEY_SIZE);
            }
            net_service_unlock(&hosts->code_service);
            SDL_Log("Network: %s typed our code: paired", event.info.name);
            break;
        case NetAccessEventType::granted:
            hosts->code_granted = event.caps;
            if (hosts->code == CodeStatus::chosen)
            {
                hosts->code = CodeStatus::paired;
                done = true;
            }
            SDL_Log("Network: it lets this phone use: %s", net_caps_name(event.caps).c_str());
            break;
        case NetAccessEventType::closed:
            if (hosts->code == CodeStatus::chosen)
            {
                hosts->code = CodeStatus::paired;   // gone before it said: nothing granted yet
                done = true;
            }
            break;
        case NetAccessEventType::code_expired:
            hosts->code = CodeStatus::failed;
            hosts->code_error = "THE CODE TIMED OUT";
            done = true;
            break;
        case NetAccessEventType::pairing_requested:
            net_service_lock(&hosts->code_service);
            net_access_refuse_pairing(&hosts->code_service.access, event.peer);
            net_service_unlock(&hosts->code_service);
            break;
        default:
            break;
        }
    }
    if (done)
    {
        net_service_stop(&hosts->code_service);
        hosts->code_running = false;
    }
}

void hosts_end_code(Hosts* hosts)
{
    if (hosts->code_running)
    {
        net_service_lock(&hosts->code_service);
        net_access_end_code(&hosts->code_service.access);
        net_service_unlock(&hosts->code_service);
        net_service_stop(&hosts->code_service);
        hosts->code_running = false;
    }
    std::memset(hosts->code_digits, 0, sizeof(hosts->code_digits));
    hosts->code = CodeStatus::idle;
}

bool hosts_show_code(Hosts* hosts, const char* beacon)
{
    if (!hosts->ok)
    {
        return false;
    }
    hosts_end_code(hosts);
    hosts->code = CodeStatus::failed;
    hosts->code_error = "NO NETWORK";
    hosts->code_host.clear();
    hosts->code_granted = 0;
    std::memset(hosts->code_key, 0, sizeof(hosts->code_key));
    NetKeypair identity;
    if (!net_identity_load_or_create(hosts->identity_path.c_str(), &identity))
    {
        return false;
    }
    // Any free port: nobody finds piccoletto on the LAN (it offers nothing);
    // the code's room on the beacon is how a device reaches it.
    hosts->code_service.access = NetAccess{};
    bool started = net_service_start(&hosts->code_service, 0, &hosts->device_info, &identity, hosts->trust_path.c_str());
    net_keypair_wipe(&identity);
    if (!started)
    {
        net_service_stop(&hosts->code_service);
        return false;
    }
    hosts->code_running = true;
    const char* server = beacon != nullptr && beacon[0] != '\0' ? beacon : NET_BEACON_DEFAULT_SERVER;
    net_service_set_beacon(&hosts->code_service, server);
    net_service_lock(&hosts->code_service);
    bool shown = net_access_show_code(&hosts->code_service.access, 0, hosts->code_digits);
    net_service_unlock(&hosts->code_service);
    if (!shown)
    {
        hosts_end_code(hosts);
        hosts->code = CodeStatus::failed;
        return false;
    }
    hosts->code = CodeStatus::showing;
    hosts->code_error = "";
    SDL_Log("Network: showing a pairing code on %s", server);
    return true;
}
