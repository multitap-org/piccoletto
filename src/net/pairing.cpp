// Pairing from this phone: PAIR A DEVICE on the LAN, ENTER A CODE through a
// beacon, and GENERATE PAIRING CODE (a listener of its own while the code is
// up).

#include "pairing.h"

#include "hosts_parts.h"
#include "host_link.h"
#include "known_hosts.h"

// --- PAIR A DEVICE's connection ---------------------------------------------
// NetPairTry reaches NetClientService's client through these (net_pair_flow.h:
// NetPairLinkCalls), each under the service's lock. Built for each call that
// may use them: the hosts, and the beacon for ENTER A CODE.

struct PairClient
{
    Hosts*      hosts = nullptr;
    const char* beacon = nullptr;   // ENTER A CODE goes through it (nullptr or "": the default)
};

// LAN: the device at `address`, asked to pair. Not while another connection
// runs (or is still closing).
static bool client_connect(void* user, NetAddress address)
{
    Hosts* hosts = static_cast<PairClient*>(user)->hosts;
    if (!hosts->ok)
    {
        return false;
    }
    net_client_service_lock(&hosts->net);
    bool started = !host_link_busy(hosts) && net_client_connect(&hosts->net.client, address, true);
    if (started)
    {
        hosts->link.connecting_to = address;   // (its address is kept once paired: host_link_ready)
    }
    net_client_service_unlock(&hosts->net);
    return started;
}

// ENTER A CODE through a beacon by name (multitap-net's
// net_client_pair_beacon_named: the client looks it up on its own thread).
// The connection still in use (closing: CANCEL, then ENTER A CODE at once)
// isn't a failure of the beacon: false, the code stays typed and the next
// tap goes through. A beacon lookup that a CANCEL left doesn't count: it
// can't be stopped (DNS), and the client makes this call wait for it.
static bool client_pair_beacon(void* user, const char* code)
{
    PairClient* pair_client = static_cast<PairClient*>(user);
    Hosts* hosts = pair_client->hosts;
    if (!hosts->ok)
    {
        return false;
    }
    const char* beacon = pair_client->beacon != nullptr && pair_client->beacon[0] != '\0' ? pair_client->beacon
                                                                                          : NET_BEACON_DEFAULT_SERVER;
    net_client_service_lock(&hosts->net);
    bool blocked = host_link_busy(hosts);
    bool started = !blocked && net_client_pair_beacon_named(&hosts->net.client, beacon, code);
    if (started)
    {
        hosts->link.connecting_to = NetAddress{};
    }
    net_client_service_unlock(&hosts->net);
    if (blocked)
    {
        SDL_Log("Pairing: the last connection is still closing, try again");
    }
    return started;
}

// The code typed, to the device that asked for it.
static bool client_enter_code(void* user, const char* code)
{
    Hosts* hosts = static_cast<PairClient*>(user)->hosts;
    if (!hosts->ok)
    {
        return false;
    }
    net_client_service_lock(&hosts->net);
    bool entered = net_client_enter_code(&hosts->net.client, code);
    net_client_service_unlock(&hosts->net);
    return entered;
}

// CANCEL, the time-out, a pairing done: the connection goes (a beacon lookup
// still running is dropped by the client).
static void client_close(void* user)
{
    Hosts* hosts = static_cast<PairClient*>(user)->hosts;
    if (!hosts->ok)
    {
        return;
    }
    net_client_service_lock(&hosts->net);
    net_client_close(&hosts->net.client);
    net_client_service_unlock(&hosts->net);
}

static NetPairLinkCalls client_calls(PairClient* pair_client)
{
    NetPairLinkCalls calls;
    calls.user = pair_client;
    calls.connect = client_connect;
    calls.pair_beacon = client_pair_beacon;
    calls.enter_code = client_enter_code;
    calls.close = client_close;
    return calls;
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
            hosts->code.error = Str::net_pair_timed_out;
            done = true;
            break;
        case NetAccessEventType::code_ended:
            // Too many wrong guesses at the shown code in total (multitap-net
            // ends it at NET_PAIR_SHOWN_CODE_MAX_FAILURES, 10; one device's own
            // tries run out after 5, pairing_failed below): it's gone; RETRY
            // shows a new one.
            hosts->code.status = CodeStatus::failed;
            hosts->code.error = Str::net_refused_wrong_code;
            done = true;
            SDL_Log("Network: our code was ended after too many wrong guesses");
            break;
        case NetAccessEventType::pairing_failed:
            // A device ran out of tries at our code: it is closed, the code
            // stays up for another (piccolo shows its PAIRING FAILED card).
            hosts->code.notice = Str::net_refused_wrong_code;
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
    hosts->code.error = Str::pair_network_error;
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
}

// Where the host just paired is in hosts.known.list now (by its key: the list
// may move before DONE); -1 when none is paired or it is gone (forgotten
// before DONE).
int32_t pairing_host_index(const Hosts* hosts)
{
    const NetPairTry* attempt = &hosts->pair.try_;
    if (attempt->step != NetPairStep::done)
    {
        return -1;
    }
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        if (std::memcmp(hosts->known.list[i].key, attempt->host_key, NET_KEY_SIZE) == 0)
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
    int32_t count = hosts_listed_count(hosts);
    if (row >= 0 && row < count)
    {
        // A device already paired is listed but can't be picked for pairing.
        const NetFoundDevice* found = hosts_listed(hosts, row);
        if (!found->paired)
        {
            pick.kind = PairPickKind::device;
            pick.address = found->address;
        }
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
    int32_t count = hosts_listed_count(hosts);
    if (pick->kind == PairPickKind::code)
    {
        return count;
    }
    if (pick->kind == PairPickKind::device)
    {
        for (int32_t i = 0; i < count; i++)
        {
            const NetFoundDevice* found = hosts_listed(hosts, i);
            if (!found->paired && known_hosts_same_address(found->address, pick->address))
            {
                return i;
            }
        }
    }
    return -1;
}

// Once a frame while PAIR is open: what the try did since the last look
// (hosts_update fed it), each told once. An end wins over a wrong code.
PairingFollowed pairing_follow(Hosts* hosts)
{
    PairingFollowed followed = PairingFollowed::nothing;
    if (hosts->pair.ended)
    {
        followed = PairingFollowed::failed;
    }
    else if (hosts->pair.code_wrong)
    {
        followed = PairingFollowed::code_wrong;
    }
    hosts->pair.ended = false;
    hosts->pair.code_wrong = false;
    return followed;
}

// The try waits for the device (typing, checking): the client is its own.
bool pairing_waiting(const Hosts* hosts)
{
    NetPairStep step = hosts->pair.try_.step;
    return step == NetPairStep::typing || step == NetPairStep::checking;
}

// PAIR on a device found on this network: it pops its code up for us to type.
// `now`: the press, where the 5 minutes count from (hosts_update's clock). A
// connection that can't start ends the try at once (COULDN'T CONNECT, the
// library's refusal): false.
bool pairing_start_with_device(Hosts* hosts, const NetFoundDevice* found, double now)
{
    if (found == nullptr || found->paired)
    {
        SDL_Log("Pairing: no device to pair");
        return false;
    }
    PairClient pair_client;
    pair_client.hosts = hosts;
    NetPairLinkCalls calls = client_calls(&pair_client);
    hosts->pair.code_wrong = false;
    bool started = net_pair_try_start_device(&hosts->pair.try_, &calls, found, now);
    if (!started && hosts->pair.try_.notice != NetPairNotice::none)
    {
        hosts->pair.ended = true;   // (it ended in the call: no event follows)
    }
    return started;
}

// PAIR on ENTER A CODE: the code first, then the beacon. False if a try runs.
bool pairing_start_with_code(Hosts* hosts, double now)
{
    hosts->pair.code_wrong = false;
    return net_pair_try_start_code(&hosts->pair.try_, now);
}

// The code typed (a whole one: net_pair_code_valid): to the device that
// asked for it, or, for ENTER A CODE, through `beacon` ("" = the default) to
// find who shows it. False when nothing waits for it or the connection can't
// take it now (the code stays typed: tap again).
bool pairing_submit_code(Hosts* hosts, const char* typed, const char* beacon)
{
    PairClient pair_client;
    pair_client.hosts = hosts;
    pair_client.beacon = beacon;
    NetPairLinkCalls calls = client_calls(&pair_client);
    return net_pair_try_submit(&hosts->pair.try_, &calls, typed);
}

// PAIR A DEVICE back to its list (CANCEL, DONE, leaving PAIR): a pairing
// still running is stopped, a paired connection let go. The notice stays.
void pairing_back_to_list(Hosts* hosts)
{
    PairClient pair_client;
    pair_client.hosts = hosts;
    NetPairLinkCalls calls = client_calls(&pair_client);
    net_pair_try_leave(&hosts->pair.try_, &calls, false);
}

// hosts_update, under the connection's lock: one of the connection's events
// while the try waits (the device shows its code, a wrong one, paired,
// refused, closed). No call of the try's runs here (they take the lock).
void pairing_take_event(Hosts* hosts, const NetClientEvent* event, double now)
{
    NetPairTryNews news = net_pair_try_take(&hosts->pair.try_, event, now);
    if (news == NetPairTryNews::code_wrong)
    {
        hosts->pair.code_wrong = true;
    }
    else if (news == NetPairTryNews::ended)
    {
        hosts->pair.ended = true;
        SDL_Log("Pairing: ended (%s)", net_pair_try_notice_english(&hosts->pair.try_));
    }
}

// hosts_update, every frame and outside the lock (the close takes it): a try
// waiting NET_PAIR_WAIT_SECONDS since its press gives up, PAIRING TIMED OUT.
void pairing_expire(Hosts* hosts, double now)
{
    PairClient pair_client;
    pair_client.hosts = hosts;
    NetPairLinkCalls calls = client_calls(&pair_client);
    if (net_pair_try_expire(&hosts->pair.try_, &calls, now))
    {
        hosts->pair.ended = true;
    }
}
