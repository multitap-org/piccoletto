// Pairing from this phone: PAIR A DEVICE on the LAN, ENTER A CODE through a
// beacon, and GENERATE PAIRING CODE (a listener of its own while the code is
// up).

#include "pairing.h"

#include "hosts_parts.h"
#include "beacon_lookup.h"
#include "host_link.h"
#include "known_hosts.h"

// --- PAIR A DEVICE and ENTER A CODE -----------------------------------------

// A pairing started: PAIR follows it in hosts->pair.status.
static void start_pairing(Hosts* hosts)
{
    hosts->pair.status = PairStatus::busy;
    hosts->pair.paired_index = -1;
    hosts->pair.code_needed = false;
    hosts->pair.retry = false;
    hosts->pair.host = NetDeviceInfo{};
    hosts->link.refusal = NetClientRefusal::none;
    hosts->pair.still_known = false;
}

static bool pair_locked(Hosts* hosts, NetAddress address)
{
    if (!hosts->ok || host_link_busy(hosts))
    {
        return false;
    }
    if (!net_client_connect(&hosts->net.client, address, true))
    {
        return false;
    }
    start_pairing(hosts);
    hosts->link.connecting_to = address;
    hosts->pair.beacon.clear();
    return true;
}

static bool pair_enter_locked(Hosts* hosts, const char* code)
{
    if (hosts->pair.status != PairStatus::busy || !hosts->pair.code_needed || code == nullptr ||
        !net_client_enter_code(&hosts->net.client, code))
    {
        return false;
    }
    hosts->pair.code_needed = false;
    return true;
}

// ENTER A CODE can't start now: the connection is still in use (closing),
// or a lookup someone still wants is running. A lookup that was left
// (CANCEL) doesn't count: it can't be stopped (DNS), so the new one waits
// for it (pair_internet_locked queues it).
static bool code_pairing_blocked(const Hosts* hosts)
{
    return hosts->net.client.state != NetClientState::idle ||
           (hosts->resolve.thread != nullptr && !hosts->resolve.cancelled);
}

static bool pair_internet_locked(Hosts* hosts, const char* code, const char* beacon)
{
    if (!hosts->ok || code_pairing_blocked(hosts) || code == nullptr || !net_pair_code_valid(code))
    {
        return false;
    }
    std::string name = beacon != nullptr ? beacon : "";
    beacon_lookup_use(hosts, name);
    if (hosts->lan)
    {
        // Its addresses first (hosts_update pairs once they're found);
        // after the left lookup ends, when one still runs.
        if (hosts->resolve.thread != nullptr)
        {
            hosts->resolve.queued = true;
            hosts->resolve.queued_beacon = name;
        }
        else if (!beacon_lookup_start(hosts, name))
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
    hosts->link.connecting_to = NetAddress{};
    hosts->pair.beacon = name;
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
// (a LAN request) is refused: piccoletto offers nothing to grant. A device
// whose user never ticks (never presses DONE, stays connected) would keep
// PAIR waiting until CANCEL: after NET_PAIR_WAIT_SECONDS it gives up. The
// device stays paired; what it lets us use comes with the next connection.
void pairing_code_update(Hosts* hosts, double now)
{
    if (!hosts->code.running)
    {
        return;
    }
    bool done = false;
    NetAccessEvent event;
    // The listener's thread adds to the queue under the service's lock, so
    // taking from it needs the lock too (net_service.h: "Locked"). One lock
    // around the loop: the mutex isn't recursive.
    net_service_lock(&hosts->code.service);
    while (net_service_next(&hosts->code.service, &event))
    {
        switch (event.type)
        {
        case NetAccessEventType::paired:
            hosts->code.status = CodeStatus::chosen;
            hosts->code.deadline = now + NET_PAIR_WAIT_SECONDS;
            hosts->code.host = event.info.name;
            hosts->code.granted_known = false;
            hosts->code.notice = HOSTS_NO_TEXT;
            hosts->code.kind = event.info.kind;
            if (event.device >= 0 &&
                static_cast<size_t>(event.device) < hosts->code.service.access.trust.devices.size())
            {
                std::memcpy(hosts->code.key, hosts->code.service.access.trust.devices[static_cast<size_t>(event.device)].key,
                            NET_KEY_SIZE);
            }
            SDL_Log("Network: %s typed our code: paired", event.info.name);
            break;
        case NetAccessEventType::granted:
            hosts->code.granted = event.caps;
            hosts->code.granted_known = true;
            if (hosts->code.status == CodeStatus::chosen)
            {
                hosts->code.status = CodeStatus::paired;
                done = true;
            }
            SDL_Log("Network: it lets this phone use: %s", net_caps_name(event.caps).c_str());
            break;
        case NetAccessEventType::closed:
            if (hosts->code.status == CodeStatus::chosen)
            {
                hosts->code.status = CodeStatus::paired;   // gone before it said: nothing granted yet
                done = true;
            }
            break;
        case NetAccessEventType::code_expired:
            hosts->code.status = CodeStatus::failed;
            hosts->code.error = Str::pair_timed_out;
            done = true;
            break;
        case NetAccessEventType::code_ended:
            // Too many wrong guesses at the shown code in total (multitap-net
            // ends it at NET_PAIR_SHOWN_CODE_MAX_FAILURES, 10; one device's own
            // tries run out after 5, pairing_failed below): it's gone; RETRY
            // shows a new one.
            hosts->code.status = CodeStatus::failed;
            hosts->code.error = Str::pair_too_many;
            done = true;
            SDL_Log("Network: our code was ended after too many wrong guesses");
            break;
        case NetAccessEventType::pairing_failed:
            // A device ran out of tries at our code: it is closed, the code
            // stays up for another (piccolo shows its PAIRING FAILED card).
            hosts->code.notice = Str::pair_too_many;
            SDL_Log("Network: a device ran out of tries at our code");
            break;
        case NetAccessEventType::pairing_requested:
            net_access_refuse_pairing(&hosts->code.service.access, event.peer);
            break;
        default:
            break;
        }
    }
    net_service_unlock(&hosts->code.service);
    // (The shown code can't time out any more: one code, one device, and it
    // ended when the device typed it. This is the step after.)
    if (hosts->code.status == CodeStatus::chosen && now >= hosts->code.deadline)
    {
        // It is paired (the device typed our code); only what it lets us use
        // isn't known yet: PAIRED WITH, NOT KNOWN YET (as piccolo on its side).
        hosts->code.status = CodeStatus::paired;
        done = true;
        SDL_Log("Network: %s never said what it lets this phone use: paired, that comes with a connection", hosts->code.host.c_str());
    }
    if (done)
    {
        net_service_stop(&hosts->code.service);
        hosts->code.running = false;
    }
}

void pairing_end_shown(Hosts* hosts)
{
    if (hosts->code.running)
    {
        net_service_lock(&hosts->code.service);
        net_access_end_code(&hosts->code.service.access);
        net_service_unlock(&hosts->code.service);
        net_service_stop(&hosts->code.service);
        hosts->code.running = false;
    }
    std::memset(hosts->code.digits, 0, sizeof(hosts->code.digits));
    hosts->code.status = CodeStatus::idle;
}

bool hosts_show_code(Hosts* hosts, const char* beacon)
{
    if (!hosts->ok)
    {
        return false;
    }
    pairing_end_shown(hosts);
    hosts->code.status = CodeStatus::failed;
    hosts->code.error = Str::pair_no_network;
    hosts->code.host.clear();
    hosts->code.granted = 0;
    std::memset(hosts->code.key, 0, sizeof(hosts->code.key));
    NetKeypair identity;
    if (!net_identity_load_or_create(hosts->identity_path.c_str(), &identity))
    {
        return false;
    }
    // Any free port: nobody finds piccoletto on the LAN (it offers nothing);
    // the code's room on the beacon is how a device reaches it.
    hosts->code.service.access = NetAccess{};
    bool started = net_service_start(&hosts->code.service, 0, &hosts->device_info, &identity, hosts->trust_path.c_str());
    net_keypair_wipe(&identity);
    if (!started)
    {
        net_service_stop(&hosts->code.service);
        return false;
    }
    hosts->code.running = true;
    const char* server = beacon != nullptr && beacon[0] != '\0' ? beacon : NET_BEACON_DEFAULT_SERVER;
    net_service_set_beacon(&hosts->code.service, server);
    net_service_lock(&hosts->code.service);
    bool shown = net_access_show_code(&hosts->code.service.access, 0, hosts->code.digits);
    net_service_unlock(&hosts->code.service);
    if (!shown)
    {
        pairing_end_shown(hosts);
        hosts->code.status = CodeStatus::failed;
        return false;
    }
    hosts->code.status = CodeStatus::showing;
    hosts->code.error = HOSTS_NO_TEXT;
    SDL_Log("Network: showing a pairing code on %s", server);
    return true;
}

// --- PAIR A DEVICE's steps --------------------------------------------------

// PAIR was opened: the list, nothing picked. (The beacon stays: a link set it.)
void pairing_reset(Pairing* pairing)
{
    pairing->pick = PairPick{};
    pairing->last = PairStatus::idle;
    pairing->phase = PairDevicePhase::list;
    pairing->internet = false;
    pairing->since = 0.0;
    pairing->timed_out = false;
    pairing->name.clear();
    pairing->has_host = false;
    std::memset(pairing->host_key, 0, sizeof(pairing->host_key));
}

// Where the host just paired is in hosts.known.list now; -1 when there is none or
// it is gone (forgotten before DONE).
int32_t pairing_host_index(const Pairing* pairing, const Hosts* hosts)
{
    if (!pairing->has_host)
    {
        return -1;
    }
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        if (std::memcmp(hosts->known.list[i].key, pairing->host_key, NET_KEY_SIZE) == 0)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

// What the list's `row` is now: a device that can be paired, ENTER A CODE (the
// row after the last one), or nothing.
PairPick pairing_pick_at(const Hosts* hosts, int32_t row)
{
    PairPick pick;
    int32_t count = hosts_unpaired_count(hosts);
    if (row >= 0 && row < count)
    {
        pick.kind = PairPickKind::device;
        pick.address = hosts_unpaired(hosts, row)->address;
    }
    else if (row == count)
    {
        pick.kind = PairPickKind::code;
    }
    return pick;
}

// The row `pick` is on in the list as it is now; -1 when nothing is picked
// or the device picked is no longer there.
int32_t pairing_pick_row(const Hosts* hosts, const PairPick* pick)
{
    int32_t count = hosts_unpaired_count(hosts);
    if (pick->kind == PairPickKind::code)
    {
        return count;
    }
    if (pick->kind == PairPickKind::device)
    {
        for (int32_t i = 0; i < count; i++)
        {
            if (known_hosts_same_address(hosts_unpaired(hosts, i)->address, pick->address))
            {
                return i;
            }
        }
    }
    return -1;
}

// Once a frame while PAIR is open: takes what hosts.pair.status reported since the
// last one (paired, failed, a code to type, a wrong code), and gives up a step
// that waited NET_PAIR_WAIT_SECONDS (as piccolo: PAIRING TIMED OUT, the list again).
PairingFollowed pairing_follow(Pairing* pairing, Hosts* hosts, double now)
{
    PairingFollowed followed = PairingFollowed::nothing;
    bool waiting = pairing->phase == PairDevicePhase::typing || pairing->phase == PairDevicePhase::checking;
    if (waiting && pairing->since == 0.0)
    {
        pairing->since = now;
    }
    if (waiting && now - pairing->since >= NET_PAIR_WAIT_SECONDS)
    {
        SDL_Log("Pairing: nothing for %u s: timed out", static_cast<unsigned>(NET_PAIR_WAIT_SECONDS));
        hosts_cancel(hosts);
        pairing->phase = PairDevicePhase::list;
        pairing->internet = false;
        pairing->since = 0.0;
        pairing->timed_out = true;
        pairing->last = hosts->pair.status;
        return PairingFollowed::failed;
    }
    if (hosts->pair.status == PairStatus::paired)
    {
        pairing->phase = PairDevicePhase::done;
        pairing->since = 0.0;
        // Held by its key: the list may change before DONE.
        int32_t index = hosts->pair.paired_index;
        pairing->has_host = index >= 0 && index < static_cast<int32_t>(hosts->known.list.size());
        if (pairing->has_host)
        {
            std::memcpy(pairing->host_key, hosts->known.list[static_cast<size_t>(index)].key, NET_KEY_SIZE);
        }
        hosts->pair.status = PairStatus::idle;
    }
    if (hosts->pair.status == PairStatus::failed && pairing->last != PairStatus::failed)
    {
        // Back to the list, saying why (a new try starts over).
        pairing->phase = PairDevicePhase::list;
        pairing->since = 0.0;
        followed = PairingFollowed::failed;
    }
    pairing->last = hosts->pair.status;
    // A wrong code: the device shows a new one, typed again.
    if (hosts->pair.code_needed && pairing->phase == PairDevicePhase::checking)
    {
        pairing->phase = PairDevicePhase::typing;
        if (followed == PairingFollowed::nothing)
        {
            followed = PairingFollowed::code_wrong;
        }
    }
    if (hosts->pair.code_needed && hosts->pair.host.name[0] != '\0')
    {
        pairing->name = hosts->pair.host.name;   // ENTER A CODE: now we know who
    }
    return followed;
}

// PAIR A DEVICE back to its list: a pairing still running is stopped.
void pairing_back_to_list(Pairing* pairing, Hosts* hosts)
{
    hosts_cancel(hosts);
    pairing->phase = PairDevicePhase::list;
    pairing->internet = false;
    pairing->since = 0.0;
    pairing->name.clear();
}

// PAIR was tapped: whatever the last try left is gone.
void pairing_new_try(Pairing* pairing, Hosts* hosts)
{
    hosts->pair.status = PairStatus::idle;
    pairing->timed_out = false;
    if (pairing->phase == PairDevicePhase::checking)
    {
        pairing->phase = PairDevicePhase::typing;
    }
}

// A device on this network (its index among the unpaired ones): it pops its
// code up for us to type. False if the request couldn't go out (the try
// failed: hosts.pair.status says so).
bool pairing_start_with_device(Pairing* pairing, Hosts* hosts, int32_t unpaired_index)
{
    const FoundHost* found = hosts_unpaired(hosts, unpaired_index);
    pairing->internet = false;
    pairing->name = found->name;
    if (!hosts_pair(hosts, found->address))
    {
        hosts->pair.status = PairStatus::failed;
        hosts->link.refusal = NetClientRefusal::connection;
        return false;
    }
    pairing->phase = PairDevicePhase::typing;
    pairing->since = 0.0;
    return true;
}

// ENTER A CODE: the code first, then the beacon.
void pairing_start_with_code(Pairing* pairing)
{
    pairing->internet = true;
    pairing->name.clear();
    pairing->phase = PairDevicePhase::typing;
    pairing->since = 0.0;
}

// The code typed (a whole one: net_pair_code_valid): to the device that
// asked for it, or, for ENTER A CODE, to the beacon to find who shows it.
void pairing_submit_code(Pairing* pairing, Hosts* hosts, const char* typed)
{
    if (hosts->pair.code_needed)
    {
        if (hosts_pair_enter(hosts, typed))
        {
            pairing->phase = PairDevicePhase::checking;
        }
    }
    else if (pairing->internet && hosts->pair.status != PairStatus::busy)
    {
        // The last connection is still closing (CANCEL, then ENTER A CODE at
        // once): not a failure of the beacon, so nothing is blamed on it. The
        // code stays typed and the next tap goes through. (A lookup CANCEL
        // left isn't that: the pairing waits for it.)
        net_client_service_lock(&hosts->net);
        bool blocked = code_pairing_blocked(hosts);
        net_client_service_unlock(&hosts->net);
        if (blocked)
        {
            SDL_Log("Pairing: the last connection is still closing, try again");
            return;
        }
        if (hosts_pair_internet(hosts, typed, pairing->beacon.c_str()))
        {
            pairing->phase = PairDevicePhase::checking;
        }
        else
        {
            hosts->pair.status = PairStatus::failed;
            hosts->link.refusal = NetClientRefusal::beacon_unreachable;
        }
    }
}

// The connection reported: the device popped its code up (a new one after a wrong try):
// PAIR asks for it (hosts_pair_enter).
void pairing_code_asked(Hosts* hosts, const NetClientEvent* event)
{
    hosts->pair.code_needed = true;
    hosts->pair.retry = event->retry;
    hosts->pair.host = event->host;
    SDL_Log("Network: %s shows a code%s", event->host.name, event->retry ? " (the last one was wrong)" : "");
}
