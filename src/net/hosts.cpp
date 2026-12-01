// The hosts as a whole: start and end, the name, one host by its index, and
// the frame's update, which takes what the connection reported.

#include "hosts_parts.h"
#include "platform.h"
#include "beacon_lookup.h"
#include "discovery.h"
#include "host_link.h"
#include "host_ports.h"
#include "host_texts.h"
#include "known_hosts.h"
#include "pairing.h"
#include "remote_stream.h"
#include "speed_test.h"

// --- Start and end ----------------------------------------------------------

bool hosts_create(Hosts* hosts, const char* settings_dir, const NetDeviceInfo* info)
{
    std::string dir = settings_dir;
    hosts->info_path = dir + "/hosts.cfg";
    settings_file_load(&hosts->info, hosts->info_path.c_str());
    if (!net_init())
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Network: can't start; pairing and playing are off");
        return false;
    }
    NetKeypair identity;
    std::string identity_path = dir + "/net_identity.cfg";
    if (!net_identity_load_or_create(identity_path.c_str(), &identity))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Network: no identity at %s; pairing and playing are off",
                     identity_path.c_str());
        net_shutdown();
        return false;
    }
    hosts->identity_path = identity_path;
    hosts->trust_path = dir + "/net_devices.cfg";
    hosts->device_info = *info;
    // Before 2026-11-25 the hosts had a list of their own: it joins the
    // paired devices once (one record per device).
    std::string old_hosts = dir + "/net_hosts.cfg";
    NetTrust trust;
    net_trust_file_lock();
    // A list that is there but unreadable is not an empty one: merging into
    // it would save over every pairing. The merge waits for a start where
    // the file reads.
    if (net_trust_load(&trust, hosts->trust_path.c_str()))
    {
        net_trust_merge_old_hosts(&trust, hosts->trust_path.c_str(), old_hosts.c_str());
    }
    net_trust_file_unlock();
    bool created = net_client_service_start(&hosts->net, &identity, info, hosts->trust_path.c_str());
    net_keypair_wipe(&identity);
    if (!created)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Network: no socket; pairing and playing are off");
        net_client_service_stop(&hosts->net);
        net_shutdown();
        return false;
    }
    // The LAN (discovery, ENet): not in a browser, which has only WebRTC;
    // there every host is met through its beacon.
    hosts->lan = PICCOLETTO_HAS_LAN && net_host_create_client(&hosts->discovery);
    if (!hosts->lan)
    {
        SDL_Log("Network: no LAN here: hosts are met across the internet (pair links)");
    }
    net_client_service_lock(&hosts->net);
    known_hosts_rebuild(hosts);
    net_client_service_unlock(&hosts->net);
    hosts->ok = true;
    char fingerprint[64];
    net_key_fingerprint(hosts->net.client.our_key, fingerprint, sizeof(fingerprint));
    SDL_Log("Network: this phone is %s, %u paired host(s)", fingerprint, static_cast<unsigned>(hosts->known.size()));
    return true;
}

void hosts_destroy(Hosts* hosts)
{
    if (!hosts->ok)
    {
        return;
    }
    hosts_end_code(hosts);
    net_client_service_lock(&hosts->net);
    net_client_close(&hosts->net.client);
    net_client_service_unlock(&hosts->net);
    net_client_service_stop(&hosts->net);
    if (hosts->resolve.thread != nullptr)
    {
        SDL_WaitThread(hosts->resolve.thread, nullptr);   // DNS can't be interrupted: at most its timeout
        hosts->resolve.thread = nullptr;
    }
    if (hosts->lan)
    {
        net_host_destroy(&hosts->discovery);
    }
    net_shutdown();
    hosts->ok = false;
}

void hosts_set_name(Hosts* hosts, const char* phone_name)
{
    // As net_client_create keeps it: cut the way the messages carry it.
    uint8_t bytes[NET_DEVICE_NAME_MAX];
    size_t size = net_pair_name_bytes(phone_name, bytes);
    std::memset(hosts->device_info.name, 0, sizeof(hosts->device_info.name));
    std::memcpy(hosts->device_info.name, bytes, size);
    net_client_service_lock(&hosts->net);
    hosts->net.client.name.assign(reinterpret_cast<const char*>(bytes), size);
    std::memcpy(hosts->net.client.info.name, hosts->device_info.name, sizeof(hosts->device_info.name));
    net_client_service_unlock(&hosts->net);
}

const KnownHost* hosts_host(const Hosts* hosts, int32_t index)
{
    if (index == HOSTS_GUEST)
    {
        return hosts->has_guest ? &hosts->guest_host : nullptr;
    }
    if (index < 0 || index >= static_cast<int32_t>(hosts->known.size()))
    {
        return nullptr;
    }
    return &hosts->known[static_cast<size_t>(index)];
}

// --- What the connection reported -------------------------------------------

// A message from the host (control or input).
static void on_message(Hosts* hosts, const NetClientEvent* event)
{
    if (event->channel == NetChannel::input)
    {
        net_speed_receive(&hosts->speed.receiver, event->data, event->size, net_seconds());
        return;
    }
    NetSpeedReport report;
    if (event->size > 0 && event->data[0] == NET_SPEED_REPORT && net_speed_read_report(event->data, event->size, &report))
    {
        speed_test_report(hosts, &report);
        return;
    }
    // What the host applies of our stream_tuning (again whenever it changes).
    if (event->size > 0 && event->data[0] == NET_STREAM_TUNING_RESULT)
    {
        NetStreamTuning result;
        if (net_stream_read_tuning(event->data, event->size, NET_STREAM_TUNING_RESULT, &result))
        {
            if (!hosts->has_tuning_result || result.delay_ms != hosts->tuning_result.delay_ms ||
                result.delay != hosts->tuning_result.delay)
            {
                SDL_Log("Network: the host runs the stream with a %u ms frame delay (mode %d), run-ahead %u",
                        static_cast<unsigned>(result.delay_ms), static_cast<int>(result.delay),
                        static_cast<unsigned>(result.run_ahead));
            }
            hosts->tuning_result = result;
            hosts->has_tuning_result = true;
        }
        return;
    }
    // GO HEADLESS: the host's state (the answer to ours, or a change on its side).
    if (event->size > 0 && event->data[0] == NET_STREAM_HEADLESS_STATE)
    {
        bool on = false;
        bool yours = false;
        if (net_stream_read_headless_state(event->data, event->size, &on, &yours))
        {
            if (on != hosts->headless_on || yours != hosts->headless_yours)
            {
                SDL_Log("Network: the host %s", on ? (yours ? "is headless: this phone has the game" : "is headless for another device")
                                                   : "shows its window again");
            }
            hosts->headless_on = on;
            hosts->headless_yours = yours;
        }
        return;
    }
    // DEVICES: who plays on the host's ports (asked for, then sent whenever it changes).
    if (event->size > 0 && event->data[0] == static_cast<uint8_t>(NetSettingsMessage::devices))
    {
        uint32_t id = 0;
        if (net_settings_read_devices(event->data, event->size, &id, &hosts->devices))
        {
            hosts->devices_known = true;
        }
        return;
    }
    // The actions the host offers us (sent when connected, again whenever
    // the list or a state in it changes): only PAUSE is used so far.
    if (event->size > 0 && event->data[0] == static_cast<uint8_t>(NetSettingsMessage::actions_result))
    {
        uint32_t id = 0;
        std::vector<NetAction> actions;
        if (net_settings_read_actions(event->data, event->size, &id, &actions))
        {
            bool offered = false;
            uint32_t causes = 0;
            for (size_t i = 0; i < actions.size(); i++)
            {
                if (actions[i].key == "pause" && actions[i].kind == NetActionKind::toggle)
                {
                    offered = true;
                    causes = actions[i].state;
                }
            }
            if (offered && causes != hosts->pause_causes)
            {
                SDL_Log("Network: the host's game %s (causes 0x%x)", causes != 0 ? "is paused" : "runs", causes);
            }
            hosts->pause_offered = offered;
            hosts->pause_causes = offered ? causes : 0;
        }
        return;
    }
    // A guest's port at the host (or none: it watches).
    uint8_t guest_port = NET_GUEST_NO_PORT;
    if (event->size > 0 && net_guest_read_port(event->data, event->size, &guest_port))
    {
        if (guest_port != hosts->guest_port)
        {
            SDL_Log("Network: as a guest, %s", guest_port == NET_GUEST_NO_PORT ? "no port (watching)" : "on a port");
        }
        hosts->guest_port = guest_port;
        hosts->pad_port = guest_port == NET_GUEST_NO_PORT ? static_cast<int8_t>(-1) : static_cast<int8_t>(guest_port);
        hosts->controllers_known = true;
        return;
    }
    // Whether a game runs (sent when connected and when it changes).
    if (event->size > 0 && event->data[0] == NET_GAME_STATE_MESSAGE)
    {
        if (net_content_read_game_state(event->data, event->size, &hosts->game))
        {
            hosts->game_known = true;
            if (hosts->linked == HOSTS_GUEST && !hosts->game.game.empty())
            {
                // A guest knows its host by the game (no name was paired).
                char title[NET_GUEST_MAX_TITLE + 1];
                net_guest_title_clean(hosts->game.game.c_str(), title);
                hosts->guest_host.name = title;
            }
            SDL_Log("Network: the host %s", hosts->game.running ? "runs a game" : "runs no game");
        }
        return;
    }
    // Where our pads play (asked when connected, pushed when it changes).
    if (event->size > 0 && event->data[0] == static_cast<uint8_t>(NetSettingsMessage::controllers))
    {
        uint32_t id = 0;
        NetControllers controllers;
        if (net_settings_read_controllers(event->data, event->size, &id, &controllers))
        {
            if (controllers.pad_ports[0] != hosts->pad_port)
            {
                SDL_Log("Network: this phone's pad is on port %d", controllers.pad_ports[0] + 1);
            }
            hosts->pad_port = controllers.pad_ports[0];
            hosts->controllers_known = true;
        }
    }
}

// An event of the connection that was closed to make room for a new one:
// the new one (`linked`) hasn't been started yet (connect_pending: it waits
// for the old one to be gone), so what the client reports is still the old
// one's. (Not while FORGET or a pairing has the client: those are theirs.)
static bool stale_event(const Hosts* hosts)
{
    return hosts->connect_pending && hosts->pending_unpair < 0 && hosts->pair != PairStatus::busy;
}

static void update_locked(Hosts* hosts, double now)
{
    discovery_send(hosts, now);
    beacon_lookup_done(hosts);
    NetClientEvent event;
    while (net_client_service_next(&hosts->net, &event))
    {
        switch (event.type)
        {
        case NetClientEventType::none:
            break;
        case NetClientEventType::message:
            on_message(hosts, &event);
            break;
        case NetClientEventType::ready:
            if (stale_event(hosts))
            {
                break;   // the connection being closed got through just before: it is on its way out
            }
            if (hosts->pending_unpair >= 0)
            {
                // FORGET reached the host: tell it, then it's gone here too.
                int32_t index = hosts->pending_unpair;
                hosts->pending_unpair = -1;
                if (index < static_cast<int32_t>(hosts->known.size()))
                {
                    uint8_t key[NET_KEY_SIZE];
                    std::memcpy(key, hosts->known[static_cast<size_t>(index)].key, NET_KEY_SIZE);
                    // The address may answer as another paired device now
                    // (it changed hands): that one isn't told anything and
                    // the connection to it goes; the one forgotten goes here only.
                    const std::vector<NetTrustedDevice>* devices = &hosts->net.client.trust.devices;
                    bool same = event.device >= 0 && static_cast<size_t>(event.device) < devices->size() &&
                                std::memcmp((*devices)[static_cast<size_t>(event.device)].key, key, NET_KEY_SIZE) == 0;
                    if (!same)
                    {
                        SDL_Log("Network: another paired device answered there; forgotten here only");
                        net_client_close(&hosts->net.client);
                        known_hosts_forget_here(hosts, index);
                        break;
                    }
                    net_client_unpair(&hosts->net.client, static_cast<uint32_t>(event.device));
                    known_hosts_forget_info(hosts, key);
                    known_hosts_rebuild(hosts);
                    known_hosts_removed(hosts, index);
                    SDL_Log("Network: unpaired on both sides");
                }
                break;
            }
            if (hosts->link != LinkStatus::connecting && hosts->pair != PairStatus::busy)
            {
                // Nothing waits for a connection: it got through after it
                // was left (hosts_disconnect, CANCEL, before this drain) and
                // its close is on the way. It doesn't come back as connected.
                SDL_Log("Network: a connection left before it was up got through; it is closing");
                net_client_close(&hosts->net.client);
                break;
            }
            host_link_on_ready(hosts, &event, hosts->connecting_to);
            if (hosts->link == LinkStatus::ready)
            {
                hosts->next_stats = 0.0;   // the first ping right away
                hosts->pad_sender = NetRetroPadSender{};
                hosts->pad_port = -1;
                hosts->controllers_known = false;
                hosts->game_known = false;
                hosts->devices_known = false;
                hosts->devices.clear();
                hosts->headless_on = false;
                hosts->headless_yours = false;
                hosts->pause_offered = false;
                host_ports_request(hosts);
                if (hosts->stream_flags != 0)
                {
                    bool asked = net_client_service_set_stream(&hosts->net, hosts->stream_flags);
                    SDL_Log("Network: remote play %s", asked ? "asked for" : "NOT asked for (not ready)");
                    hosts->has_tuning_result = false;
                    remote_stream_send_tuning(hosts);
                }
                if (hosts->linked == HOSTS_GUEST)
                {
                    // A guest: its port comes by itself; no speed test, no controllers.
                    hosts->guest_port = NET_GUEST_NO_PORT;
                    hosts->measure_wanted = false;
                    break;
                }
                uint8_t request[16];
                size_t size = net_settings_write_controllers_request(request, sizeof(request), hosts->next_request++);
                net_client_send(&hosts->net.client, NetChannel::control, request, size);
                const KnownHost* host = &hosts->known[static_cast<size_t>(hosts->linked)];
                // Any paired level may run it (Andrés, 2026-11-20).
                if (!host->measured || hosts->measure_wanted)
                {
                    speed_test_start(hosts);
                }
                hosts->measure_wanted = false;
            }
            break;
        case NetClientEventType::unpaired:
        {
            // The host unpaired us: net_client dropped it from our list.
            SDL_Log("Network: the host unpaired this phone");
            if (hosts->linked >= 0 && hosts->linked < static_cast<int32_t>(hosts->known.size()))
            {
                known_hosts_forget_info(hosts, hosts->known[static_cast<size_t>(hosts->linked)].key);
            }
            int32_t gone = hosts->linked;
            known_hosts_rebuild(hosts);
            hosts->link = LinkStatus::failed;
            hosts->linked = -1;
            if (gone >= 0)
            {
                known_hosts_removed(hosts, gone);   // (its connection is already over)
            }
            hosts->refusal = NetClientRefusal::not_paired;
            break;
        }
        case NetClientEventType::caps:
            if (event.guest)
            {
                hosts->guest_level = event.guest_level;
                SDL_Log("Network: the host set this guest to %s",
                        event.guest_level == NetGuestLevel::play ? "watch + play" : "watch");
                break;
            }
            if (hosts->linked >= 0 && hosts->linked < static_cast<int32_t>(hosts->known.size()))
            {
                KnownHost* host = &hosts->known[static_cast<size_t>(hosts->linked)];
                // Told live (and in the welcome when it changed offline). The
                // UI reads host->granted each frame; the host already stopped
                // what it no longer lets us use (the stream, headless).
                SDL_Log("Network: %s lets this phone use: %s", host->name.c_str(), net_caps_name(event.caps).c_str());
                host->granted = event.caps;
                // SETTINGS granted with DEVICES wanted: ask now; taken away: the list goes.
                if ((event.caps & NET_CAP_SETTINGS) != 0)
                {
                    host_ports_request(hosts);
                }
                else
                {
                    hosts->devices_known = false;
                    hosts->devices.clear();
                }
            }
            break;
        case NetClientEventType::refused:
            if (stale_event(hosts))
            {
                // The connection we closed while it was still connecting
                // reports its end: not the new host's failure (it was taken
                // for it: back to HOME, or a needless try through the beacon).
                SDL_Log("Network: the connection left before it was up has closed");
                break;
            }
            SDL_Log("Network: refused (%s)", hosts_refusal_text(event.refusal));
            if (hosts->pending_unpair >= 0)
            {
                // FORGET couldn't tell the host: forget it here anyway.
                int32_t index = hosts->pending_unpair;
                hosts->pending_unpair = -1;
                if (index < static_cast<int32_t>(hosts->known.size()))
                {
                    known_hosts_forget_here(hosts, index);
                }
                break;
            }
            hosts->refusal = event.refusal;
            if (hosts->pair == PairStatus::busy)
            {
                hosts->pair = PairStatus::failed;
                // Welcomed by a host we don't know while pairing: it still
                // lists this phone (forgotten here, not there), so it didn't
                // ask for the code, and its key can't be trusted without it.
                if (event.refusal == NetClientRefusal::unknown_host)
                {
                    hosts->refusal_still_known = true;
                }
            }
            // A host paired on the LAN that didn't answer at its LAN address
            // (the phone left home): through the default beacon instead,
            // once this connection is gone (Andrés, 2026-11-21).
            if (hosts->link == LinkStatus::connecting && event.refusal == NetClientRefusal::connection &&
                hosts->connecting_to.port != 0 && !hosts->lan_failed && hosts->linked >= 0 &&
                hosts->linked < static_cast<int32_t>(hosts->known.size()) &&
                !hosts->known[static_cast<size_t>(hosts->linked)].online)
            {
                SDL_Log("Network: no answer on the LAN; through the beacon");
                hosts->lan_failed = true;
                hosts->connect_pending = true;
                hosts->refusal = NetClientRefusal::none;
                break;
            }
            if (hosts->link == LinkStatus::connecting)
            {
                // Nobody there, on the LAN or through its beacon: OFFLINE on
                // HOME until it answers again. (A host that answered and said
                // no is there.)
                bool nobody = event.refusal == NetClientRefusal::connection ||
                              event.refusal == NetClientRefusal::beacon_unreachable ||
                              event.refusal == NetClientRefusal::host_offline ||
                              event.refusal == NetClientRefusal::no_route;
                if (nobody && hosts->linked >= 0 && hosts->linked < static_cast<int32_t>(hosts->known.size()))
                {
                    hosts->known[static_cast<size_t>(hosts->linked)].unreachable = true;
                }
                hosts->link = LinkStatus::failed;
                hosts->measure_wanted = false;
                hosts->measure_only = false;
            }
            break;
        case NetClientEventType::code_needed:
            // The device popped its code up (a new one after a wrong try):
            // PAIR asks for it (hosts_pair_enter).
            hosts->pair_code_needed = true;
            hosts->pair_retry = event.retry;
            hosts->pair_host = event.host;
            SDL_Log("Network: %s shows a code%s", event.host.name, event.retry ? " (the last one was wrong)" : "");
            break;
        case NetClientEventType::closed:
            speed_test_stop(hosts);
            hosts->game_known = false;
            hosts->pause_offered = false;
            hosts->devices_known = false;
            hosts->devices.clear();
            hosts->headless_on = false;
            hosts->headless_yours = false;
            if (hosts->link == LinkStatus::ready)
            {
                hosts->link = LinkStatus::failed;
                hosts->refusal = NetClientRefusal::connection;
                // A guest the host said goodbye to: why.
                if (event.guest && event.guest_bye == NetGuestBye::kicked)
                {
                    hosts->refusal = NetClientRefusal::guest_kicked;
                }
                else if (event.guest && event.guest_bye == NetGuestBye::ended)
                {
                    hosts->refusal = NetClientRefusal::guest_link;
                    hosts->guest_ended = true;
                }
            }
            break;
        }
    }
    // The device file changed (a save of ours, or GENERATE PAIRING CODE's
    // listener paired a device): what each says is refreshed; a device more
    // or less rebuilds the list, when nothing holds an index into it.
    if (hosts->known_generation != hosts->net.client.trust_generation && hosts->pending_unpair < 0)
    {
        known_hosts_refresh(hosts, !host_link_busy(hosts));
    }
    if (hosts->connect_pending && !host_link_busy(hosts))
    {
        hosts->connect_pending = false;
        bool valid = hosts->linked == HOSTS_GUEST ||
                     (hosts->linked >= 0 && hosts->linked < static_cast<int32_t>(hosts->known.size()));
        if (!valid || !host_link_start(hosts, hosts->linked))
        {
            hosts->link = LinkStatus::failed;
            hosts->refusal = NetClientRefusal::connection;
        }
    }
    if (hosts->link != LinkStatus::ready)
    {
        hosts->has_stats = false;
    }
    else if (now >= hosts->next_stats)
    {
        hosts->next_stats = now + STATS_SECONDS;
        hosts->has_stats = net_client_stats(&hosts->net.client, &hosts->stats);
    }
    speed_test_update(hosts);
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
    pairing_code_update(hosts, now);
}
