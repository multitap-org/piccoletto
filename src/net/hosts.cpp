// The hosts as a whole: start and end, the name, one host by its index, and
// the frame's update, which takes what the connection reported.

#include "hosts_parts.h"
#include "platform.h"
#include "discovery.h"
#include "guest_link.h"
#include "host_link.h"
#include "host_ports.h"
#include "host_texts.h"
#include "known_hosts.h"
#include "paired_link.h"
#include "pairing.h"
#include "remote_stream.h"
#include "speed_test.h"

#include "host_fs.h"

// --- Start and end ----------------------------------------------------------

bool hosts_create(Hosts* hosts, const char* settings_folder, const NetDeviceInfo* info)
{
    std::string dir = settings_folder;
    hosts->settings_folder = dir;
    hosts->known.info_path = dir + "/hosts.cfg";
    // There but unreadable (hosts-common's host_fs_access: also a folder that
    // can't be entered, which settings_file_load would take for "no file")
    // must never look new and be saved over.
    hosts->known.info_unreadable = host_fs_access(hosts->known.info_path.c_str()) == HostFsAccess::unreadable ||
                                   !settings_file_load(&hosts->known.info, hosts->known.info_path.c_str());
    if (!net_init())
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Network: can't start; pairing and playing are off");
        return false;
    }
    // This phone's key and the paired list, as piccolo opens its own
    // (multitap-net's net_identity_open: the identity made the first time,
    // the hosts' old list from before 2026-11-25 merged once, never into a
    // list that is there but unreadable).
    hosts->identity_path = dir + "/" + NET_IDENTITY_FILE;
    hosts->identity_unreadable = false;
    NetKeypair identity;
    NetIdentityLoad load = net_identity_open(settings_folder, &identity, &hosts->trust_path);
    if (load != NetIdentityLoad::loaded && load != NetIdentityLoad::created)
    {
        // A key that is there but unreadable (never made anew: that would
        // undo every pairing) is told to the user (the SETTINGS COULD NOT BE
        // READ card).
        hosts->identity_unreadable = load == NetIdentityLoad::unreadable;
        net_keypair_wipe(&identity);
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Network: %s in %s; pairing and playing are off",
                     hosts->identity_unreadable ? "net_identity.cfg is there but can't be read" : "no identity", settings_folder);
        net_shutdown();
        return false;
    }
    net_discovery_list_set_own_key(&hosts->found.list, identity.public_key);   // (GENERATE PAIRING CODE's listener answers too)
    known_hosts_move_reach(hosts, hosts->trust_path.c_str());   // hosts.cfg's addresses and beacons, once
    hosts->device_info = *info;
    bool created = net_client_service_start(&hosts->net, &identity, info, hosts->trust_path.c_str());
    if (!created)
    {
        net_keypair_wipe(&identity);
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Network: no socket; pairing and playing are off");
        net_client_service_stop(&hosts->net);
        net_shutdown();
        return false;
    }
    // The LAN (discovery, ENet): not in a browser, which has only WebRTC;
    // there every host is met through its beacon.
    hosts->lan = PICCOLETTO_HAS_LAN && net_host_create_client(&hosts->found.discovery);
    if (!hosts->lan)
    {
        SDL_Log("Network: no LAN here: hosts are met across the internet (pair links)");
    }
    // Always discoverable while open (Andrés, 2026-12-17), and a quiet link
    // to every paired host on the LAN (in a browser, through its beacon). Neither stops networking when it
    // can't start: GENERATE PAIRING CODE tries the listener again.
    pairing_listener_start(hosts, &identity);
    paired_link_start(hosts, &identity);
    net_keypair_wipe(&identity);
    net_client_service_lock(&hosts->net);
    known_hosts_rebuild(hosts);
    net_client_service_unlock(&hosts->net);
    hosts->ok = true;
    char fingerprint[64];
    net_key_fingerprint(hosts->net.client.our_key, fingerprint, sizeof(fingerprint));
    SDL_Log("Network: this phone is %s, %u paired host(s)", fingerprint, static_cast<unsigned>(hosts->known.list.size()));
    return true;
}

void hosts_destroy(Hosts* hosts)
{
    public_room_lookup_shutdown(&hosts->guest.lookup);
    if (!hosts->ok)
    {
        return;
    }
    pairing_end_shown(hosts);
    paired_link_stop(hosts);
    pairing_listener_stop(hosts);
    net_client_service_lock(&hosts->net);
    net_client_close(&hosts->net.client);
    net_client_service_unlock(&hosts->net);
    net_client_service_stop(&hosts->net);
    if (hosts->lan)
    {
        net_host_destroy(&hosts->found.discovery);
    }
    net_shutdown();
    hosts->ok = false;
}

void hosts_set_name(Hosts* hosts, const char* phone_name)
{
    // GENERATE PAIRING CODE's listener says the name from device_info; the
    // client takes it now or, while a connection runs, at the next one
    // (multitap-net's net_client_set_name, as piccolo's link). Both cut and
    // cleaned the way the messages carry it.
    net_device_info_set_name(&hosts->device_info, phone_name);
    net_client_service_lock(&hosts->net);
    net_client_set_name(&hosts->net.client, phone_name);
    net_client_service_unlock(&hosts->net);
    paired_link_set_name(hosts, phone_name);
    pairing_listener_set_name(hosts);
}

const KnownHost* hosts_host(const Hosts* hosts, int32_t index)
{
    if (index == HOSTS_GUEST)
    {
        return hosts->guest.set ? &hosts->guest.host : nullptr;
    }
    if (index < 0 || index >= static_cast<int32_t>(hosts->known.list.size()))
    {
        return nullptr;
    }
    return &hosts->known.list[static_cast<size_t>(index)];
}

// --- What the host told us -------------------------------------------------

// Everything the connected host told about itself goes (its game, pause,
// headless, stream tuning, where our pad plays, its ports, the link's
// counts): a connection ready, closed or left starts from nothing. One place,
// as piccolo's net_peer_forget, so a new field isn't forgotten in one of them.
void hosts_forget_state(Hosts* hosts)
{
    hosts->link.has_stats = false;
    hosts->stream.game_known = false;
    hosts->stream.pause_offered = false;
    hosts->stream.pause_causes = 0;
    hosts->stream.headless_on = false;
    hosts->stream.headless_yours = false;
    hosts->stream.has_tuning_result = false;
    hosts->stream.console_known = false;
    hosts->stream.console = NetStreamConsole{};
    hosts->stream.console_offer = NetStreamConsole{0, "", ""};
    hosts->ports.pad_sender = NetRetroPadSender{};
    hosts->ports.pointer_sender = NetRetroPadSender{};
    hosts->ports.pointer_rest = 0;
    hosts->ports.pad_port = -1;
    hosts->ports.controllers_known = false;
    hosts->ports.pad_sent = false;
    hosts->ports.pad_request = 0;
    hosts->ports.report_fresh = false;
    hosts->ports.report_fresh_at = -1.0;
    hosts->ports.devices_known = false;
    hosts->ports.devices.clear();
}

// --- What the connection reported -------------------------------------------

// A message from the host (control; a speed test's data on the input channel
// never comes here: the connection's thread counts it, net_client_service.h):
// each part knows its own.
static void on_message(Hosts* hosts, const NetClientEvent* event)
{
    bool taken = speed_test_message(hosts, event) || remote_stream_message(hosts, event) ||
                 host_ports_message(hosts, event) || guest_link_message(hosts, event);
    (void)taken;   // (a message none of them knows is one this phone has no use for)
}

static void update_locked(Hosts* hosts, double now)
{
    discovery_send(hosts, now);
    hosts->trust_unreadable = !hosts->net.client.paired.readable;
    NetClientEvent event;
    while (net_client_service_next(&hosts->net, &event))
    {
        // PAIR A DEVICE's try takes its connection's events first, in order
        // (a try starts only on an idle client: while it waits the client's
        // events are its own; one before it is stale_event's).
        bool pairing = pairing_waiting(hosts);
        if (pairing)
        {
            pairing_take_event(hosts, &event, now);
        }
        switch (event.type)
        {
        case NetClientEventType::none:
            break;
        case NetClientEventType::message:
            on_message(hosts, &event);
            break;
        case NetClientEventType::ready:
            host_link_ready(hosts, &event, pairing);
            break;
        case NetClientEventType::unpaired:
            host_link_unpaired(hosts);
            break;
        case NetClientEventType::caps:
            host_link_caps(hosts, &event);
            break;
        case NetClientEventType::refused:
            host_link_refused(hosts, &event, pairing);
            break;
        case NetClientEventType::code_needed:
            break;   // (the try's alone: it took it above)
        case NetClientEventType::netplay_room:
        case NetClientEventType::netplay_core_ok:
        case NetClientEventType::netplay_players:
            break;   // (piccolo's rooms: a host never tells them to a piccoletto)
        case NetClientEventType::closed:
            host_link_closed(hosts, &event);
            break;
        }
    }
    // The device file changed (a save of ours, or GENERATE PAIRING CODE's
    // listener paired a device): what each says is refreshed; a device more
    // or less rebuilds the list, when nothing holds an index into it (FORGET's
    // connection, net_client_unpairing, included: the host leaves the list
    // once it's over).
    if (hosts->known.generation != hosts->net.client.paired.generation && !net_client_unpairing(&hosts->net.client))
    {
        known_hosts_refresh(hosts, !host_link_busy(hosts));
    }
    guest_link_update(hosts, now);
    host_link_update(hosts, now);
    host_ports_update(hosts, now);
    speed_test_update(hosts);
    paired_link_update(hosts);
}

void hosts_update(Hosts* hosts, double now)
{
    if (!hosts->ok)
    {
        return;
    }
    net_client_service_lock(&hosts->net);
    update_locked(hosts, now);
    net_client_service_unlock(&hosts->net);
    pairing_expire(hosts, now);   // (outside the lock: its close takes it)
    pairing_code_update(hosts, now);
}
