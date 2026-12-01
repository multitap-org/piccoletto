// A beacon's addresses, looked up on a thread of its own (UDP hole punching;
// not in a browser), and what was waiting for them started when they come.

#include "beacon_lookup.h"

// The beacon's signaling for WebRTC (net_signal.h); "" = the default beacon.
void beacon_lookup_use(Hosts* hosts, const std::string& beacon)
{
    const char* name = beacon.empty() ? NET_BEACON_DEFAULT_SERVER : beacon.c_str();
    std::string url = net_signal_url(name);
    std::string stun = net_signal_stun(name);
    net_client_set_signal(&hosts->net.client, url.c_str(), stun.c_str());
}

static int SDLCALL resolve_thread(void* data)
{
    HostsResolve* resolve = static_cast<HostsResolve*>(data);
    resolve->count = net_address_resolve(resolve->name, NET_BEACON_DEFAULT_PORT, resolve->servers);
    SDL_SetAtomicInt(&resolve->done, 1);
    return 0;
}

// Starts looking up `beacon` ("" = the default one); beacon_lookup_done goes on.
// False if the last lookup hasn't ended (even if nobody wants it any more).
bool beacon_lookup_start(Hosts* hosts, const std::string& beacon)
{
    HostsResolve* resolve = &hosts->resolve;
    if (resolve->thread != nullptr)
    {
        return false;
    }
    const char* name = beacon.empty() ? NET_BEACON_DEFAULT_SERVER : beacon.c_str();
    std::snprintf(resolve->name, sizeof(resolve->name), "%s", name);
    resolve->count = 0;
    resolve->cancelled = false;
    SDL_SetAtomicInt(&resolve->done, 0);
    resolve->thread = SDL_CreateThread(resolve_thread, "piccoletto beacon lookup", resolve);
    return resolve->thread != nullptr;
}

// The lookup ended: pair or connect through the beacon if still wanted (UDP
// with the addresses found, else WebRTC through its signaling).
void beacon_lookup_done(Hosts* hosts)
{
    HostsResolve* resolve = &hosts->resolve;
    if (resolve->thread == nullptr || SDL_GetAtomicInt(&resolve->done) == 0)
    {
        return;
    }
    SDL_WaitThread(resolve->thread, nullptr);
    resolve->thread = nullptr;
    if (resolve->cancelled)
    {
        // Nobody wanted it. ENTER A CODE waiting for it: its own lookup now.
        if (resolve->queued)
        {
            resolve->queued = false;
            if (!beacon_lookup_start(hosts, resolve->queued_beacon))
            {
                hosts->link.refusal = NetClientRefusal::beacon_unreachable;
                if (hosts->pair.status == PairStatus::busy)
                {
                    hosts->pair.status = PairStatus::failed;
                }
            }
        }
        return;
    }
    NetClient* client = &hosts->net.client;
    bool started = false;
    if (resolve->pairing)
    {
        started = net_client_pair_beacon(client, resolve->servers, resolve->count, resolve->code);
    }
    else if (resolve->index == HOSTS_GUEST)
    {
        started = hosts->guest.set &&
                  net_client_join_guest(client, &hosts->guest.link, resolve->servers, resolve->count);
    }
    else
    {
        started = net_client_connect_beacon(client, resolve->servers, resolve->count,
                                            static_cast<uint32_t>(resolve->index));
    }
    SDL_Log("Network: %s through %s (%u address(es))%s", resolve->pairing ? "pairing" : "connecting", resolve->name,
            static_cast<unsigned>(resolve->count), started ? "" : ": couldn't start");
    if (started)
    {
        return;
    }
    hosts->link.refusal = NetClientRefusal::beacon_unreachable;
    if (resolve->pairing && hosts->pair.status == PairStatus::busy)
    {
        hosts->pair.status = PairStatus::failed;
    }
    if (!resolve->pairing && hosts->link.status == LinkStatus::connecting)
    {
        hosts->link.status = LinkStatus::failed;
        hosts->measure_wanted = false;
        hosts->measure_only = false;
    }
}
