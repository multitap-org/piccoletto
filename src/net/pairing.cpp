// Pairing from this phone: PAIR A DEVICE on the LAN, ENTER A CODE through a
// beacon, GENERATE PAIRING CODE and a piccolo's request (on this phone's
// listener, which runs the whole time).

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
    host_link_set_name(hosts, false);   // (a guest's session may have left the player's)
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
    host_link_set_name(hosts, false);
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

// --- This phone's listener ---------------------------------------------------

// The listener (Andrés, 2026-12-17: every picco app is discoverable while it's
// open): frontends-common's NetService on any free port, answering LAN
// discovery on `discovery_port` the whole time (shared with every app on this
// device; none in a browser), so a piccolo's PAIR A DEVICE lists this phone
// and may ask it to pair; on the beacon only while GENERATE PAIRING CODE
// shows a code. False (logged) if it can't start: GENERATE PAIRING CODE tries
// again.
bool pairing_listener_start(Hosts* hosts, const NetKeypair* identity)
{
    if (hosts->code.running)
    {
        return true;
    }
    hosts->code.service.access = NetAccess{};
    hosts->code.service.discovery_port = hosts->lan ? hosts->discovery_port : 0;
    if (!net_service_start(&hosts->code.service, 0, &hosts->device_info, identity, hosts->trust_path.c_str()))
    {
        SDL_Log("Network: this phone's listener couldn't start (not discoverable; GENERATE PAIRING CODE tries again)");
        net_service_stop(&hosts->code.service);
        return false;
    }
    if (hosts->code.service.discovery_failed)
    {
        SDL_Log("Network: LAN discovery's port %u couldn't be opened: piccolos won't find this phone",
                static_cast<unsigned>(hosts->code.service.discovery_port));
    }
    hosts->code.running = true;
    hosts->code.beacon_on = false;
    return true;
}

void pairing_listener_stop(Hosts* hosts)
{
    if (hosts->code.running)
    {
        net_service_stop(&hosts->code.service);
        hosts->code.running = false;
        hosts->code.beacon_on = false;
        net_pair_offer_network_stopped(&hosts->code.offer);
    }
}

// The phone's new name, in discovery's replies and the pairing messages from
// now on (as piccolo's net_update does for its own).
void pairing_listener_set_name(Hosts* hosts)
{
    if (!hosts->code.running)
    {
        return;
    }
    net_service_lock(&hosts->code.service);
    hosts->code.service.access.name = hosts->device_info.name;
    hosts->code.service.access.info = hosts->device_info;
    hosts->code.service.access.session.host.name = hosts->device_info.name;
    net_service_unlock(&hosts->code.service);
}

// The listener off the beacon (the shown code's pairing is over, or it went).
static void beacon_off(Hosts* hosts)
{
    if (hosts->code.beacon_on)
    {
        net_service_set_beacon(&hosts->code.service, nullptr);
        hosts->code.beacon_on = false;
    }
}

// --- GENERATE PAIRING CODE and a piccolo's request -----------------------------

// The listener's events: what happened to the code shown, or to a piccolo's
// request, through multitap-net's NetPairOffer. A piccolo that picked this
// phone in its PAIR A DEVICE asks (pair_ask): the request's code pops up on
// PAIR (app_hosts' hosts_follow), its user types it there and ticks what this
// phone may use (its DONE: `granted`); piccoletto ticks nothing (it offers
// nothing). A device that typed our code (shown or the request's) is paired at
// once (saved by the listener in the shared device file; `known` follows):
// PAIRED WITH, what it lets us use NOT KNOWN YET until its user ticked, as
// piccolo (N9). The shown code's beacon goes once that is over (told, or
// NET_PAIR_WAIT_SECONDS after the pairing for a user who never ticks: the
// device stays paired, what it lets us use comes with the next connection;
// one that leaves first is over at once), or when the code went by itself
// (timed out, guessed at too often). The listener itself stays.
void pairing_code_update(Hosts* hosts, double now)
{
    if (!hosts->code.running)
    {
        return;
    }
    NetPairOffer* offer = &hosts->code.offer;
    uint32_t news = 0;
    bool left = false;   // the device paired closed before it said what it lets us use
    NetAccessEvent event;
    // The listener's thread adds to the queue under the service's lock, so
    // taking from it needs the lock too (net_service.h: "Locked"). One lock
    // around the loop: the mutex isn't recursive.
    net_service_lock(&hosts->code.service);
    while (net_service_next(&hosts->code.service, &event))
    {
        news |= net_pair_offer_take(offer, &event, now);
        if (event.type == NetAccessEventType::closed && offer->done && !offer->done_there_known &&
            event.peer == offer->done_peer)
        {
            left = true;
        }
        if (event.type == NetAccessEventType::pairing_requested && offer->request && offer->request_peer == event.peer)
        {
            SDL_Log("Network: %s asks to pair: our code is up%s", offer->request_info.name,
                    event.retry ? " (a new one: the last was wrong)" : "");
        }
        else if (event.type == NetAccessEventType::paired && (news & NET_PAIR_NEWS_PAIRED) != 0)
        {
            SDL_Log("Network: %s typed our code: paired", offer->done_info.name);
        }
        else if (event.type == NetAccessEventType::granted && offer->done_there_known)
        {
            SDL_Log("Network: it lets this phone use: %s", net_caps_name(offer->done_there).c_str());
        }
        else if (event.type == NetAccessEventType::pairing_failed)
        {
            // A device ran out of tries at our code: it is closed, the code
            // stays up for another (piccolo shows its card).
            SDL_Log("Network: a device ran out of tries at our code");
        }
        else if (event.type == NetAccessEventType::code_ended)
        {
            // Too many wrong guesses at the shown code in total (multitap-net
            // ends it at NET_PAIR_SHOWN_CODE_MAX_FAILURES, 10; one device's own
            // tries run out after 5, pairing_failed above): it's gone; TRY
            // AGAIN shows a new one.
            SDL_Log("Network: our code was ended after too many wrong guesses");
        }
    }
    net_service_unlock(&hosts->code.service);
    if (!hosts->code.beacon_on)
    {
        return;
    }
    bool gone = (news & NET_PAIR_NEWS_CODE_GONE) != 0;
    bool told = offer->done && offer->done_there_known;
    bool never_told = offer->done && !offer->done_there_known && (left || now - offer->done_since >= NET_PAIR_WAIT_SECONDS);
    if (never_told)
    {
        SDL_Log("Network: %s never said what it lets this phone use: paired, that comes with a connection",
                offer->done_info.name);
    }
    if (gone || told || never_told)
    {
        beacon_off(hosts);
    }
}

// Leaving PAIR (CANCEL, DONE, the other tab, back): the shown code goes, a
// request up is refused (as piccolo's: closing it refuses it), PAIRED WITH is
// dismissed, the listener leaves the beacon. The listener itself stays, and so
// does a request nobody has seen yet (behind the one up, or behind PAIRED
// WITH): it comes up now.
void pairing_end_shown(Hosts* hosts)
{
    if (hosts->code.running)
    {
        net_service_lock(&hosts->code.service);
        net_pair_offer_end_shown(&hosts->code.offer, &hosts->code.service.access);
        if (pairing_request_up(hosts))
        {
            net_pair_offer_refuse(&hosts->code.offer, &hosts->code.service.access);
        }
        net_pair_offer_end_done(&hosts->code.offer);
        net_service_unlock(&hosts->code.service);
        beacon_off(hosts);
    }
    else
    {
        hosts->code.offer = NetPairOffer{};
    }
    // Nothing ticked and nothing said for the next code.
    hosts->code.offer.shown_grants = 0;
    hosts->code.offer.notice = NetPairNotice::none;
    hosts->code.failed = false;
}

bool hosts_show_code(Hosts* hosts, const char* beacon, double now)
{
    if (!hosts->ok)
    {
        return false;
    }
    pairing_end_shown(hosts);
    hosts->code.failed = true;   // until it is up
    if (!hosts->code.running)
    {
        // The listener didn't start with networking: again now.
        NetKeypair identity;
        NetIdentityLoad load = net_identity_open_file(hosts->identity_path.c_str(), &identity);
        if (load != NetIdentityLoad::loaded && load != NetIdentityLoad::created)
        {
            // (Read at start, so it went unreadable since: never made anew,
            // which would undo every pairing.)
            if (load == NetIdentityLoad::unreadable)
            {
                hosts->identity_unreadable = true;
                SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Pairing: net_identity.cfg is there but can't be read; no code");
            }
            net_keypair_wipe(&identity);
            return false;
        }
        bool started = pairing_listener_start(hosts, &identity);
        net_keypair_wipe(&identity);
        if (!started)
        {
            return false;
        }
    }
    // The code's room on the beacon is how a device elsewhere reaches it.
    const char* server = beacon != nullptr && beacon[0] != '\0' ? beacon : NET_BEACON_DEFAULT_SERVER;
    net_service_set_beacon(&hosts->code.service, server);
    hosts->code.beacon_on = true;
    net_service_lock(&hosts->code.service);
    bool shown = net_pair_offer_show(&hosts->code.offer, &hosts->code.service.access, now);
    net_service_unlock(&hosts->code.service);
    if (!shown)
    {
        pairing_end_shown(hosts);
        hosts->code.failed = true;
        return false;
    }
    hosts->code.failed = false;
    SDL_Log("Network: showing a pairing code on %s", server);
    return true;
}

// What GENERATE PAIRING CODE says went wrong: the code went by itself (timed
// out, guessed at too often), a device ran out of tries at it (the code
// stays), or nothing (HOSTS_NO_TEXT).
Str pairing_code_notice_text(const Hosts* hosts)
{
    return hosts_key_text(net_pair_offer_notice_key(&hosts->code.offer));
}

// Where the device that typed our code is in hosts.known.list now, by its key;
// -1 when none did or it is gone.
int32_t pairing_code_host_index(const Hosts* hosts)
{
    if (!hosts->code.offer.done)
    {
        return -1;
    }
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        if (std::memcmp(hosts->known.list[i].key, hosts->code.offer.done_key, NET_KEY_SIZE) == 0)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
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

// A piccolo's request to pair is up (its code to show on PAIR), not answered yet.
bool pairing_request_up(const Hosts* hosts)
{
    return hosts->code.running && hosts->code.offer.request && !hosts->code.offer.done;
}
