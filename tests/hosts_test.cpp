// hosts (src/hosts.*) against a real host in the same process (net_access,
// as piccolo runs it, answering speed tests like piccolo's main.cpp) over
// loopback: PAIR A DEVICE on the LAN (the host pops its code up, the phone
// types it; a wrong one, then a new code), connecting again as a paired
// phone with what the host grants (changed live too), the ping, a speed
// test, the host online through discovery, FORGET telling the host, the host
// unpairing the phone; REMOTE PLAY's stream (stream_start, game_state,
// stream_info, a coded frame arriving exact, stream_stop); DEVICES (the
// host's list, moving one, the list again); across the internet through a
// beacon in the same process: ENTER A CODE (the host's GENERATE PAIRING
// CODE), connecting through it, and the phone's own GENERATE PAIRING CODE
// typed by a piccolo-like client that then grants it REMOTE PLAY; the files
// from before 2026-11-25 (net_hosts.cfg, hosts.cfg's access) migrating.
//
//   piccoletto_hosts_test <scratch folder>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "beacon_net.h"
#include "beacon_server.h"
#include "host_fs.h"
#include "host_hex.h"
#include "host_ports.h"
#include "host_texts.h"
#include "hosts.h"
#include "known_hosts.h"
#include "pairing.h"
#include "net_access.h"
#include "net_client.h"
#include "net_content.h"
#include "net_pair_link.h"
#include "net_stream.h"
#include "net_settings.h"
#include "net_speed.h"
#include "retropad.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAILED: %s\n", what);
        g_failures++;
    }
}

// The test host's port: a free one (open_test_host), so two runs at once
// (the debug and the ASan tree) don't take each other's.
static NetAccess* open_test_host(const NetDeviceInfo* info, const NetKeypair* identity, const char* trust_path,
                                 uint16_t* port)
{
    for (uint32_t attempt = 0; attempt < 32; attempt++)
    {
        // Away from the beacon's range below (42000-51000) and the default port.
        uint64_t seed = static_cast<uint64_t>(SDL_GetTicksNS()) ^ (static_cast<uint64_t>(beacon_now_ms()) * 7919u);
        uint16_t candidate = static_cast<uint16_t>(32000 + (seed + attempt * 131u) % 9000);
        NetAccess* access = new NetAccess{};
        if (net_access_create(access, candidate, info, identity, trust_path))
        {
            *port = candidate;
            return access;
        }
        net_access_destroy(access);
        delete access;
    }
    return nullptr;
}

static double now_seconds()
{
    return static_cast<double>(SDL_GetTicksNS()) / 1e9;
}

// The host side: net_access and piccolo's speed test answers.
struct Pump
{
    Hosts*           hosts;
    NetAccess*       access;
    NetSpeedSender   sender;
    NetSpeedReceiver receiver;
    bool             reporting = false;
    uint16_t         last_buttons = 0;   // the newest RetroPad the phone sent
    uint32_t         retropads = 0;      // how many RetroPad packets came
    bool             streaming = false;  // the phone asked for the stream (stream_start, no stop since)
    uint32_t         stream_peer = 0;
    uint8_t          stream_flags = 0;
    NetStreamDelay   tuning_asked = NetStreamDelay::host;   // the last stream_tuning's delay mode
    bool             headless = false;   // HEADLESS MODE granted
    std::vector<NetDevice> devices;     // as piccolo's list: who plays on its ports
    uint32_t         devices_requests = 0;
    BeaconServer*    beacon_server = nullptr;   // across the internet (the last part)
    BeaconNet*       beacon_net = nullptr;
    // Pairing requests: the host pops its code up with `grant` ticked; the
    // phone's user reads it (pair_lan types it); `wrong_once` types it wrong
    // the first time (the host shows a new one).
    NetCaps          grant = NET_CAP_GAMEPAD;
    bool             wrong_once = false;
    uint32_t         requests = 0;
    std::string      first_code;         // the code the first request of a pairing showed
    std::string      last_code;          // and the last one
    std::string      to_type;            // shown, not typed yet
    // speed_result: what the phone made of each step (piccolo shows it).
    uint32_t         speed_results = 0;
    uint32_t         result_down_kbps = 0;   // the best of each direction
    uint32_t         result_up_kbps = 0;
    uint32_t         ok_down_kbps = 0;       // ... of the steps within the loss the app keeps (2%)
    uint32_t         ok_up_kbps = 0;
    // A public room: the device whose join the host was asked about last.
    uint32_t         asks = 0;
    uint32_t         asking_peer = 0;
};

static void host_send_devices(Pump* pump, uint32_t peer, uint32_t id)
{
    std::vector<uint8_t> out(1024);
    size_t size = net_settings_write_devices(out.data(), out.size(), id, &pump->devices);
    net_access_send(pump->access, peer, NetChannel::control, out.data(), size);
}

// The stream's picture: 40x30 RGB565 with a pattern that changes with `n`.
constexpr uint32_t STREAM_WIDTH = 40;
constexpr uint32_t STREAM_HEIGHT = 30;

static void stream_picture(std::vector<uint8_t>* pixels, uint32_t n)
{
    pixels->resize(STREAM_WIDTH * STREAM_HEIGHT * 2);
    for (size_t i = 0; i < pixels->size(); i++)
    {
        (*pixels)[i] = static_cast<uint8_t>((i * 7 + n * 13) & 0xFF);
    }
}

// As piccolo's net_service, for one frame: stream_info, the frame coded as a
// keyframe in chunks, and a piece of audio.
static void host_stream_frame(Pump* pump, uint32_t n, const std::vector<uint8_t>* pixels)
{
    NetStreamInfo info;
    info.width = STREAM_WIDTH;
    info.height = STREAM_HEIGHT;
    info.format = FramePixelFormat::rgb565;
    info.aspect = 4.0 / 3.0;
    info.fps = 60.0;
    info.sample_rate = 32040.0;
    std::vector<uint8_t> packet(NET_STREAM_VIDEO_HEADER + NET_STREAM_CHUNK + 64);
    size_t size = net_stream_write_info(packet.data(), packet.size(), &info);
    net_access_send(pump->access, pump->stream_peer, NetChannel::control, packet.data(), size);
    FrameDeltaEncoder encoder;
    std::vector<uint8_t> coded(frame_delta_max_size(STREAM_WIDTH, STREAM_HEIGHT, FramePixelFormat::rgb565));
    size_t coded_size = frame_delta_encode(&encoder, pixels->data(), STREAM_WIDTH, STREAM_HEIGHT,
                                           FramePixelFormat::rgb565, true, coded.data());
    uint32_t chunks = net_stream_chunk_count(coded_size);
    for (uint32_t chunk = 0; chunk < chunks; chunk++)
    {
        size = net_stream_write_video(packet.data(), packet.size(), n, true, coded.data(), coded_size, chunk);
        net_access_send(pump->access, pump->stream_peer, NetChannel::stream, packet.data(), size);
    }
    int16_t samples[2 * 64] = {};
    std::vector<uint8_t> audio(NET_STREAM_AUDIO_HEADER + sizeof(samples));
    size = net_stream_write_audio(audio.data(), audio.size(), n, info.sample_rate, samples, 0, 64);
    net_access_send(pump->access, pump->stream_peer, NetChannel::stream, audio.data(), size);
}

// As piccolo's net_speed_request / net_speed_update.
static void host_speed_request(Pump* pump, const NetAccessEvent* event)
{
    uint32_t id = 0;
    NetSpeedDirection direction = NetSpeedDirection::down;
    uint32_t rate = 0;
    uint32_t duration = 0;
    if (!net_speed_read_request(event->data, event->size, &id, &direction, &rate, &duration) || pump->sender.active ||
        pump->reporting || pump->receiver.active)
    {
        return;
    }
    double now = net_seconds();
    if (direction == NetSpeedDirection::down)
    {
        net_speed_sender_start(&pump->sender, id, event->peer, rate, duration, now);
    }
    else
    {
        net_speed_receiver_start(&pump->receiver, id, event->peer,
                                 now + static_cast<double>(duration) / 1000.0 + NET_SPEED_GRACE_SECONDS);
    }
}

static void host_speed_update(Pump* pump)
{
    double now = net_seconds();
    if (pump->sender.active)
    {
        uint8_t packet[NET_SPEED_PACKET_SIZE];
        uint32_t due = net_speed_sender_due(&pump->sender, now);
        for (uint32_t i = 0; i < due; i++)
        {
            size_t size = net_speed_write_data(packet, sizeof(packet), pump->sender.id, pump->sender.sent);
            net_access_send(pump->access, pump->sender.peer, NetChannel::input, packet, size);
            net_speed_sender_sent(&pump->sender, size);
        }
        pump->reporting = !pump->sender.active;
    }
    uint8_t out[64];
    if (pump->reporting)
    {
        NetSpeedReport report;
        report.id = pump->sender.id;
        report.direction = NetSpeedDirection::down;
        report.packets = pump->sender.sent;
        report.bytes = pump->sender.sent_bytes;
        report.seconds = pump->sender.duration;
        size_t size = net_speed_write_report(out, sizeof(out), &report);
        net_access_send(pump->access, pump->sender.peer, NetChannel::control, out, size);
        pump->reporting = false;
    }
    if (pump->receiver.active && now >= pump->receiver.until)
    {
        NetSpeedReport report;
        net_speed_receiver_report(&pump->receiver, NetSpeedDirection::up, &report);
        size_t size = net_speed_write_report(out, sizeof(out), &report);
        net_access_send(pump->access, pump->receiver.peer, NetChannel::control, out, size);
        pump->receiver.active = false;
    }
}

// The host's side alone (and the beacon): what the phone's service thread
// receives meanwhile waits in its queue until the next hosts_update.
static void pump_host(Pump* pump)
{
    if (pump->beacon_server != nullptr)
    {
        uint64_t now = beacon_now_ms();
        beacon_net_drain(pump->beacon_net, pump->beacon_server, now, BeaconSocket::PRIMARY, 64);
        beacon_net_drain(pump->beacon_net, pump->beacon_server, now, BeaconSocket::SECONDARY, 64);
        beacon_server_tick(pump->beacon_server, now);
    }
    NetAccessEvent event;
    while (net_access_poll(pump->access, &event))
    {
        if (event.type == NetAccessEventType::pairing_requested)
        {
            pump->requests++;
            if (pump->requests == 1)
            {
                pump->first_code = event.code;
            }
            pump->last_code = event.code;
            pump->to_type = event.code;
            net_access_set_pairing_grants(pump->access, event.peer, pump->grant);
            continue;
        }
        if (event.type == NetAccessEventType::guest_asking)
        {
            pump->asks++;
            pump->asking_peer = event.peer;
            continue;
        }
        if (event.type != NetAccessEventType::message)
        {
            continue;
        }
        uint32_t id = 0;
        uint8_t pad = 0;
        NetRetroPadState states[NET_INPUT_HISTORY];
        uint32_t count = 0;
        uint8_t flags = 0;
        NetSpeedResult step;
        if (event.channel == NetChannel::control && event.size > 0 && event.data[0] == NET_SPEED_REQUEST)
        {
            host_speed_request(pump, &event);
        }
        else if (event.channel == NetChannel::control && event.size > 0 && event.data[0] == NET_SPEED_RESULT &&
                 net_speed_read_result(event.data, event.size, &step))
        {
            pump->speed_results++;
            uint32_t* best = step.direction == NetSpeedDirection::down ? &pump->result_down_kbps : &pump->result_up_kbps;
            *best = step.got_kbps > *best ? step.got_kbps : *best;
            if (step.loss_per_mille <= 20)
            {
                uint32_t* ok = step.direction == NetSpeedDirection::down ? &pump->ok_down_kbps : &pump->ok_up_kbps;
                *ok = step.got_kbps > *ok ? step.got_kbps : *ok;
            }
        }
        else if (event.channel == NetChannel::control && event.size > 0 && event.data[0] == NET_STREAM_START &&
                 net_stream_read_start(event.data, event.size, &flags))
        {
            pump->streaming = true;
            pump->stream_peer = event.peer;
            pump->stream_flags = flags;
            // As piccolo: a game runs.
            NetGameState game;
            game.running = true;
            game.core_name = "Test";
            uint8_t out[256];
            size_t size = net_content_write_game_state(out, sizeof(out), &game);
            net_access_send(pump->access, event.peer, NetChannel::control, out, size);
        }
        else if (event.channel == NetChannel::control &&
                 (net_settings_read_devices_request(event.data, event.size, &id) ||
                  net_settings_read_devices_watch(event.data, event.size, &id)))   // (as piccolo: any level reads)
        {
            pump->devices_requests++;
            host_send_devices(pump, event.peer, id);
        }
        else if (event.channel == NetChannel::control && event.size > 0 &&
                 event.data[0] == static_cast<uint8_t>(NetSettingsMessage::device_port))
        {
            // As piccolo: on that port only, then the list again (id 0).
            uint32_t controller = 0;
            uint32_t device = 0;
            int8_t port = -1;
            if (net_settings_read_device_port(event.data, event.size, &controller, &device, &port))
            {
                for (size_t i = 0; i < pump->devices.size(); i++)
                {
                    if (pump->devices[i].controller == controller && pump->devices[i].device == device)
                    {
                        pump->devices[i].ports = static_cast<uint8_t>(port >= 0 ? 1u << port : 0u);
                    }
                }
                host_send_devices(pump, event.peer, 0);
            }
        }
        else if (event.channel == NetChannel::control && event.size > 0 && event.data[0] == NET_STREAM_GO_HEADLESS)
        {
            // As piccolo: granted while streaming, the state back.
            bool on = false;
            if (net_stream_read_go_headless(event.data, event.size, &on))
            {
                pump->headless = on && pump->streaming;
                uint8_t out[4];
                size_t size = net_stream_write_headless_state(out, sizeof(out), pump->headless, pump->headless);
                net_access_send(pump->access, event.peer, NetChannel::control, out, size);
            }
        }
        else if (event.channel == NetChannel::control && event.size > 0 && event.data[0] == NET_STREAM_TUNING)
        {
            // As piccolo: AUTO asked, 7 ms in use for now.
            NetStreamTuning asked;
            if (net_stream_read_tuning(event.data, event.size, NET_STREAM_TUNING, &asked))
            {
                pump->tuning_asked = asked.delay;
                NetStreamTuning result = asked;
                result.delay_ms = 7;
                uint8_t out[8];
                size_t size = net_stream_write_tuning(out, sizeof(out), NET_STREAM_TUNING_RESULT, &result);
                net_access_send(pump->access, event.peer, NetChannel::control, out, size);
            }
        }
        else if (event.channel == NetChannel::control && event.size == 1 && event.data[0] == NET_STREAM_STOP)
        {
            pump->streaming = false;
        }
        else if (event.channel == NetChannel::control &&
                 net_settings_read_controllers_request(event.data, event.size, &id))
        {
            // As piccolo: the phone's pad 0 plays on port 1.
            NetControllers controllers;
            controllers.pad_ports[0] = 0;
            uint8_t out[256];
            size_t size = net_settings_write_controllers(out, sizeof(out), id, &controllers);
            net_access_send(pump->access, event.peer, NetChannel::control, out, size);
        }
        else if (event.channel == NetChannel::input && net_input_read_retropad(event.data, event.size, &pad, states, &count))
        {
            pump->last_buttons = states[count - 1].buttons;   // oldest first
            pump->retropads++;
        }
        else if (event.channel == NetChannel::input)
        {
            net_speed_receive(&pump->receiver, event.data, event.size, net_seconds());
        }
    }
    host_speed_update(pump);
}

// One frame of the app and one of the host. While a speed test runs it
// doesn't sleep: the host's side (its sending, its socket, its acks) and the
// phone's queue drain run only here, and a millisecond's sleep stretched by a
// loaded machine (other builds) made the test lose packets of its own, end
// the test at the first rate and measure nothing; the test is of the app's
// logic, not of how fast this machine runs it.
static void pump_once(Pump* pump)
{
    pump_host(pump);
    hosts_update(pump->hosts, now_seconds());
    bool speed_test = pump->hosts->speed.running || pump->sender.active || pump->receiver.active || pump->reporting;
    if (!speed_test)
    {
        SDL_Delay(1);
    }
}

// Pumps for `seconds` of the clock, not a number of frames: a loaded machine
// runs fewer of them, and a speed test runs them unslept.
static void pump_for(Pump* pump, double seconds)
{
    double end = now_seconds() + seconds;
    while (now_seconds() < end)
    {
        pump_once(pump);
    }
}

// The test host as PAIR A DEVICE's list would have it (a row: its address and name).
static NetFoundDevice found_device(NetAddress address)
{
    NetFoundDevice found;
    found.address = address;
    found.name = "TEST HOST";
    found.kind = NetAppKind::piccolo;
    return found;
}

// PAIR A DEVICE on the LAN, as PAIR does it (pairing.h over multitap-net's
// NetPairTry): the phone asks, the host pops its code up (the pump keeps it,
// as a person reads it), the phone's user types it. Until the try is over
// (done, or back to the list).
static bool pair_lan(Pump* pump, NetAddress address)
{
    pump->to_type.clear();
    NetFoundDevice found = found_device(address);
    if (!pairing_start_with_device(pump->hosts, &found, now_seconds()))
    {
        return false;
    }
    double end = now_seconds() + 10.0;
    while (now_seconds() < end && pairing_waiting(pump->hosts))
    {
        pump_once(pump);
        if (pump->hosts->pair.try_.code_asked && !pump->to_type.empty())
        {
            std::string code = pump->to_type;
            pump->to_type.clear();
            if (pump->wrong_once)
            {
                pump->wrong_once = false;
                char* last = &code[NET_PAIR_CODE_DIGITS - 1];
                *last = *last == '9' ? '0' : static_cast<char>(*last + 1);
            }
            pairing_submit_code(pump->hosts, code.c_str(), "");
        }
    }
    return true;
}

static bool pump_until_pair_done(Pump* pump)
{
    double end = now_seconds() + 5.0;
    while (now_seconds() < end)
    {
        pump_once(pump);
        if (!pairing_waiting(pump->hosts))
        {
            return true;
        }
    }
    return false;
}

// A speed test starts: the host forgets the last one's results.
static void speed_results_reset(Pump* pump)
{
    pump->speed_results = 0;
    pump->result_down_kbps = 0;
    pump->result_up_kbps = 0;
    pump->ok_down_kbps = 0;
    pump->ok_up_kbps = 0;
}

// The speed test that just ended was measured right: data went both ways
// (each direction's first step got something through), the host was told
// each step (speed_result), and the host's speeds are the best of the steps
// within 2% loss. Not that this machine carries 5 Mbit/s with under 2% loss
// while other builds load it: that is the network's answer, not the app's.
static void check_speeds(Pump* pump, const char* what)
{
    double end = now_seconds() + 2.0;
    while (now_seconds() < end && (pump->result_down_kbps == 0 || pump->result_up_kbps == 0))
    {
        pump_once(pump);
    }
    pump_for(pump, 0.2);   // (the last step's result, sent with the end)
    const Hosts* hosts = pump->hosts;
    bool kept = !hosts->known.list.empty() && hosts->known.list[0].measured && hosts->known.list[0].down_kbps == pump->ok_down_kbps &&
                hosts->known.list[0].up_kbps == pump->ok_up_kbps;
    char text[160];
    std::snprintf(text, sizeof(text), "%s: data both ways, every step told to the host, the best within 2%% kept", what);
    check(kept && pump->speed_results >= 2 && pump->result_down_kbps > 0 && pump->result_up_kbps > 0, text);
}

// Pumps until the speed test is over (or `seconds` pass).
static void end_wait(Pump* pump, double seconds)
{
    double end = now_seconds() + seconds;
    while (now_seconds() < end && pump->hosts->speed.running)
    {
        pump_once(pump);
    }
}

// Until the connected host lets the phone use `caps` (told live, no reconnect).
static bool pump_until_granted(Pump* pump, NetCaps caps)
{
    double end = now_seconds() + 5.0;
    while (now_seconds() < end)
    {
        pump_once(pump);
        if (!pump->hosts->known.list.empty() && pump->hosts->known.list[0].granted == caps)
        {
            return true;
        }
    }
    return false;
}

static bool pump_until_link_done(Pump* pump)
{
    double end = now_seconds() + 5.0;
    while (now_seconds() < end)
    {
        pump_once(pump);
        if (pump->hosts->link.status != LinkStatus::connecting)
        {
            return true;
        }
    }
    return false;
}

// The connection went through the beacon. The client is the service
// thread's: read under its lock, as the app does.
static bool via_beacon(Hosts* hosts)
{
    net_client_service_lock(&hosts->net);
    bool through = hosts->net.client.via_beacon;
    net_client_service_unlock(&hosts->net);
    return through;
}

// What the phone uses; everything it can get from a piccolo.
constexpr NetCaps PHONE_USES = NET_CAP_GAMEPAD | NET_CAP_STREAM | NET_CAP_SETTINGS;

static NetDeviceInfo device_info(const char* name, NetAppKind kind, NetCaps offers, NetCaps uses)
{
    NetDeviceInfo info;
    std::snprintf(info.name, sizeof(info.name), "%s", name);
    info.kind = kind;
    info.offers = offers;
    info.uses = uses;
    return info;
}

// The client's state, read under the service's lock.
static NetClientState client_state(Hosts* hosts)
{
    net_client_service_lock(&hosts->net);
    NetClientState state = hosts->net.client.state;
    net_client_service_unlock(&hosts->net);
    return state;
}

// Left (hosts_disconnect) after the connection got through but before the
// app took its `ready`: that ready, taken afterwards, doesn't bring the
// connection back.
static void ready_after_leaving(Pump* pump)
{
    Hosts* hosts = pump->hosts;
    double end = now_seconds() + 5.0;
    while (now_seconds() < end && client_state(hosts) != NetClientState::idle)
    {
        pump_once(pump);
    }
    check(hosts_connect(hosts, 0) && !hosts->link.connect_pending, "left early: connect");
    end = now_seconds() + 5.0;
    while (now_seconds() < end && client_state(hosts) != NetClientState::ready)
    {
        pump_host(pump);   // (no hosts_update: the ready waits in the queue)
        SDL_Delay(1);
    }
    check(client_state(hosts) == NetClientState::ready && hosts->link.status == LinkStatus::connecting,
          "left early: through, the app not told yet");
    hosts_disconnect(hosts);
    pump_for(pump, 0.25);
    check(hosts->link.status == LinkStatus::idle && hosts->link.linked == -1 && !hosts->speed.running,
          "left early: the ready taken later doesn't connect it again");
}

// A second paired device ("GHOST", a key nobody has) joins the phone's device
// file with a long global IPv6 address: the list reads it back whole
// (net_devices.cfg's round trip), and the host already there stays online
// through the rebuild. Then FORGET of GHOST at an address where the test host
// answers (an address that changed hands): GHOST is forgotten here only, the
// test host stays paired on both sides, and the connection made to tell it
// doesn't stay open.
static void ghost_host(Pump* pump, const std::string& phone_dir, const NetAccess* access, NetAddress host_address)
{
    Hosts* hosts = pump->hosts;
    KnownHost ghost;
    std::memset(ghost.key, 0xEE, NET_KEY_SIZE);
    ghost.name = "GHOST";
    check(net_address_from_text("2001:db8:1234:5678:9abc:def0:1234:5678", 50123, &ghost.address), "ghost: its address");
    known_hosts_write_info(hosts, &ghost);
    std::string trust_path = phone_dir + "/net_devices.cfg";
    NetTrust trust;
    net_trust_file_lock();
    bool loaded = net_trust_load(&trust, trust_path.c_str());
    net_trust_add(&trust, ghost.key, "GHOST");
    int32_t added = net_trust_find(&trust, ghost.key);
    if (added >= 0)
    {
        trust.devices[static_cast<size_t>(added)].address = ghost.address;   // (where the client keeps it, n17)
    }
    bool saved = loaded && added >= 0 && net_trust_save(&trust, trust_path.c_str());
    net_trust_file_unlock();
    check(saved, "ghost: in the phone's device file");
    double end = now_seconds() + 5.0;
    while (now_seconds() < end && hosts->known.list.size() != 2)
    {
        pump_once(pump);
    }
    int32_t index = -1;
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        index = std::memcmp(hosts->known.list[i].key, ghost.key, NET_KEY_SIZE) == 0 ? static_cast<int32_t>(i) : index;
    }
    check(hosts->known.list.size() == 2 && index >= 0, "ghost: in the list");
    if (index < 0)
    {
        return;
    }
    check(net_address_equal(hosts->known.list[static_cast<size_t>(index)].address, ghost.address),
          "ghost: a long IPv6 address survives net_devices.cfg");
    const KnownHost* other = &hosts->known.list[index == 0 ? 1u : 0u];
    check(other->name == "TEST HOST" && other->online, "ghost: the host already listed stays online through the rebuild");
    hosts->known.list[static_cast<size_t>(index)].address = host_address;   // (as discovery would find it there)
    hosts->known.list[static_cast<size_t>(index)].online = true;
    hosts_forget(hosts, index);
    net_client_service_lock(&hosts->net);
    bool telling = net_client_unpairing(&hosts->net.client);
    net_client_service_unlock(&hosts->net);
    check(telling, "ghost: FORGET connects to tell it");
    end = now_seconds() + 5.0;
    while (now_seconds() < end && hosts->known.list.size() != 1)
    {
        pump_once(pump);
    }
    check(hosts->known.list.size() == 1 && hosts->known.list[0].name == "TEST HOST" && access->paired.trust.devices.size() == 1,
          "ghost: another device answered: GHOST forgotten here only, the host paired on both sides");
    bool idle = false;
    end = now_seconds() + 5.0;
    while (now_seconds() < end && !idle)
    {
        pump_once(pump);
        net_client_service_lock(&hosts->net);
        idle = hosts->net.client.state == NetClientState::idle;
        net_client_service_unlock(&hosts->net);
    }
    check(idle && hosts->link.status == LinkStatus::idle, "ghost: the connection made to tell it is closed");
}

// HOME's refresh left halfway (down measured, up running): no data for the
// host, neither half nor zero shown as a speed, and hosts.cfg keeps the last
// completed test. Then the host is let finish its half before the next test.
static void speed_test_interrupted(Pump* pump, const std::string& phone_dir)
{
    Hosts* hosts = pump->hosts;
    if (hosts->known.list.size() != 1)
    {
        check(false, "interrupted: one paired host");
        return;
    }
    char hex[2 * NET_KEY_SIZE + 1];
    host_bytes_to_hex(hosts->known.list[0].key, NET_KEY_SIZE, hex, sizeof(hex));
    std::string section = std::string("host:") + hex;
    SettingsFile before;
    settings_file_load(&before, (phone_dir + "/hosts.cfg").c_str());
    const char* before_down = settings_file_get(&before, section.c_str(), "down_kbps");
    std::string kept_down = before_down != nullptr ? before_down : "(none)";
    check(hosts_measure(hosts, 0), "interrupted: refresh starts");
    double end = now_seconds() + 60.0;
    while (now_seconds() < end && !(hosts->speed.running && hosts->speed.direction == NetSpeedDirection::up))
    {
        pump_once(pump);
    }
    check(hosts->speed.running && hosts->speed.direction == NetSpeedDirection::up, "interrupted: down done, up running");
    hosts_disconnect(hosts);
    check(!hosts_measuring(hosts, 0) && hosts->known.list[0].down_kbps == 0 && hosts->known.list[0].up_kbps == 0,
          "interrupted: no data (HOME shows no speed)");
    SettingsFile saved;
    settings_file_load(&saved, (phone_dir + "/hosts.cfg").c_str());
    const char* down = settings_file_get(&saved, section.c_str(), "down_kbps");
    check(kept_down == (down != nullptr ? down : "(none)"), "interrupted: hosts.cfg keeps the last completed test");
    // (The up request may reach the host only now: its half runs a second
    // and a half from then, and it takes one test at a time.)
    double settled = now_seconds() + 2.0;
    end = now_seconds() + 6.0;
    while (now_seconds() < end && (now_seconds() < settled || pump->sender.active || pump->receiver.active || pump->reporting))
    {
        pump_once(pump);
    }
}

// The phone shows its code; a piccolo elsewhere types it and its user then
// does nothing: the phone says PAIRED WITH at once, NOT KNOWN YET (n9), and
// keeps its listener for what it grants until NET_PAIR_WAIT_SECONDS after the
// pairing, then stops it. (The wait is minutes: the pairing is moved back.)
static void code_typed_never_ticked(Pump* pump, const std::string& root, const char* beacon_name,
                                    const NetAddress* beacon_address)
{
    Hosts* hosts = pump->hosts;
    std::string dir = root + "/never_ticks";
    check(host_fs_make_directories(dir.c_str()), "never ticks: its folder");
    NetKeypair identity;
    check(net_identity_load_or_create((dir + "/identity.cfg").c_str(), &identity), "never ticks: its identity");
    NetDeviceInfo info = device_info("BOB'S DECK", NetAppKind::piccolo, NET_CAPS_ALL, NET_CAP_SHARE | NET_CAP_SETTINGS);
    NetClient* other = new NetClient{};
    check(net_client_create(other, &identity, &info, (dir + "/devices.cfg").c_str()), "never ticks: its client");
    check(hosts_show_code(hosts, beacon_name, now_seconds()) && hosts->code.offer.shown, "never ticks: the phone shows a code");
    pump_for(pump, 0.5);   // its listener registers with the beacon
    check(net_client_pair_beacon(other, beacon_address, 1, hosts->code.offer.shown_code), "never ticks: the piccolo types it");
    double end = now_seconds() + 10.0;
    while (now_seconds() < end && !hosts->code.offer.done)
    {
        pump_once(pump);
        NetClientEvent event;
        while (net_client_poll(other, &event))
        {
        }
    }
    check(hosts->code.offer.done && !hosts->code.offer.done_there_known && std::strcmp(hosts->code.offer.done_info.name, "BOB'S DECK") == 0 &&
              hosts->code.running,
          "never ticks: typed, PAIRED WITH at once, NOT KNOWN YET, waiting for what it grants");
    check(hosts->code.offer.done_since > now_seconds() - 60.0, "never ticks: minutes to tick");
    for (int32_t i = 0; i < 20; i++)
    {
        pump_once(pump);
        NetClientEvent event;
        while (net_client_poll(other, &event))
        {
        }
    }
    check(hosts->code.running && hosts->code.offer.done, "never ticks: still waiting before the wait is over");
    hosts->code.offer.done_since = now_seconds() - NET_PAIR_WAIT_SECONDS - 1.0;
    pump_once(pump);
    check(hosts->code.offer.done && !hosts->code.offer.done_there_known,
          "never ticks: past the wait it is still shown paired, what it grants not known yet (n9)");
    check(hosts->code.running && !hosts->code.beacon_on, "never ticks: off the beacon; the listener stays (discoverable)");
    pairing_end_shown(hosts);
    net_client_destroy(other);
    delete other;
    net_keypair_wipe(&identity);
}


// Updates a phone until a host named `name` is in its list (the paired list
// is followed a frame later), at most a second.
static void pump_until_known(Hosts* hosts, const char* name)
{
    double end = now_seconds() + 1.0;
    while (now_seconds() < end)
    {
        hosts_update(hosts, now_seconds());
        for (size_t i = 0; i < hosts->known.list.size(); i++)
        {
            if (hosts->known.list[i].name == name)
            {
                return;
            }
        }
        SDL_Delay(1);
    }
}

// --- The paired link (Andrés, 2026-12-17) -----------------------------------

// Pumps until the only paired host is (or isn't) ONLINE; the seconds it took,
// or a negative number if it didn't within `seconds`.
static double pump_until_online(Pump* pump, bool online, double seconds)
{
    double start = now_seconds();
    while (now_seconds() - start < seconds)
    {
        pump_once(pump);
        Hosts* hosts = pump->hosts;
        if (hosts->known.list.size() == 1 && hosts->known.list[0].online == online)
        {
            return now_seconds() - start;
        }
    }
    return -1.0;
}

// The host's connections from paired devices now.
static uint32_t host_authorized_peers(const NetAccess* access)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < NET_MAX_PEERS; i++)
    {
        count += access->peers[i].state == NetAccessPeerState::authorized ? 1u : 0u;
    }
    return count;
}

// Two paired devices that are both online always keep a basic connection
// (bugs 2, 3 and 7 of 2026-12-16): with no mode open the phone's paired link
// is up, a change of grants on the host reaches it (and is kept), a host
// that stops answering is OFFLINE within a second and ONLINE again within a
// second of coming back, and FORGET on the host reaches the idle phone. The
// phone is paired with the test host (one host) on entry, and again on exit.
static void paired_link_checks(Pump* pump, const std::string& phone_dir, const NetDeviceInfo* phone_info,
                               NetAddress address)
{
    hosts_disconnect(pump->hosts);
    pump_for(pump, 0.3);   // the modes' connection gone
    check(pump->hosts->known.list.size() == 1, "paired link: one paired host");
    if (pump->hosts->known.list.size() != 1)
    {
        return;
    }
    check(pump_until_online(pump, true, 3.0) >= 0.0 &&
              net_paired_links_up(&pump->hosts->paired.links, pump->hosts->known.list[0].key) &&
              pump->hosts->link.status != LinkStatus::ready,
          "paired link: with no mode open the host is ONLINE through its paired link");
    pump_for(pump, 0.2);
    // Light (Andrés, 2026-12-17): the host holds the link, but nothing there
    // shows it (DEVICES' "connected now", FILE TRANSFER and the players count
    // authorized peers only) and it takes none of the 8 places.
    check(host_authorized_peers(pump->access) == 0 && net_access_link_count(pump->access) == 1 &&
              net_access_session_count(pump->access) == 0,
          "paired link: the host holds the phone's link, invisible (no authorized peer, no session place)");

    // GAMEPAD / REMOTE PLAY: the link stays up beside the modes' connection.
    check(hosts_connect(pump->hosts, 0) && pump_until_link_done(pump) && pump->hosts->link.status == LinkStatus::ready,
          "paired link: a mode connects");
    pump_for(pump, 0.5);
    check(net_paired_links_up(&pump->hosts->paired.links, pump->hosts->known.list[0].key) &&
              net_access_link_count(pump->access) == 1 && net_access_session_count(pump->access) == 1 &&
              host_authorized_peers(pump->access) == 1 && pump->hosts->known.list[0].online,
          "paired link: it survives a mode (one session and the link, the host sees one device)");
    // The host goes silent mid-mode for 5 s (frozen, no goodbye; Andrés,
    // 2026-12-17): RECONNECTING within about a second through the link; the
    // modes' connection isn't dropped: it's silent (CONNECTING held with a
    // countdown) and simply goes on when the host answers again.
    {
        double start = now_seconds();
        while (now_seconds() - start < 3.0 && !pump->hosts->known.list[0].reconnecting)
        {
            hosts_update(pump->hosts, now_seconds());   // (the phone only: the host isn't pumped)
            SDL_Delay(1);
        }
        double reconnecting = now_seconds() - start;
        std::printf("paired link: RECONNECTING %.3f s after the host went silent mid-mode\n", reconnecting);
        check(!pump->hosts->known.list[0].online && pump->hosts->known.list[0].reconnecting && reconnecting <= 1.5,
              "paired link: a host silent mid-mode is RECONNECTING within about a second");
        bool held = false;
        while (now_seconds() - start < 5.0)
        {
            hosts_update(pump->hosts, now_seconds());
            held = held || hosts_pad_link(pump->hosts).silent_ms >= NET_SESSION_SILENT_MS;
            SDL_Delay(1);
        }
        check(held && pump->hosts->link.status == LinkStatus::ready && hosts_pad_link(pump->hosts).silent_ms >= 4000,
              "paired link: ... the mode holds through 5 s of silence (CONNECTING held, not dropped)");
        double back = now_seconds();
        while (now_seconds() - back < 2.0 && hosts_pad_link(pump->hosts).silent_ms >= NET_SESSION_SILENT_MS)
        {
            pump_once(pump);
        }
        check(pump->hosts->link.status == LinkStatus::ready && hosts_pad_link(pump->hosts).silent_ms < NET_SESSION_SILENT_MS,
              "paired link: the host answers again and the mode just goes on");
        check(pump_until_online(pump, true, 3.0) >= 0.0 && !pump->hosts->known.list[0].reconnecting,
              "paired link: ... and the host is ONLINE again");
    }
    hosts_disconnect(pump->hosts);
    pump_for(pump, 0.3);
    check(pump_until_online(pump, true, 3.0) >= 0.0, "paired link: ONLINE again once the host answers");

    // A change of what the host lets the phone use reaches it idle (bug 3),
    // saved in its paired list, and kept after the phone restarts.
    NetCaps before = pump->hosts->known.list[0].granted;
    NetCaps changed = before == (NET_CAP_GAMEPAD | NET_CAP_STREAM) ? NET_CAP_GAMEPAD : (NET_CAP_GAMEPAD | NET_CAP_STREAM);
    check(pump->access->paired.trust.devices.size() == 1, "paired link: the host lists the phone");
    net_access_set_grants(pump->access, 0, changed);
    double start = now_seconds();
    while (now_seconds() - start < 3.0 && pump->hosts->known.list[0].granted != changed)
    {
        pump_once(pump);
    }
    double took = now_seconds() - start;
    std::printf("paired link: a grant change reached the idle phone in %.3f s\n", took);
    check(pump->hosts->known.list[0].granted == changed && took < 1.0,
          "paired link: a grant change on the host reaches the idle phone within a second");
    pump_for(pump, 0.1);
    {
        NetTrust saved;
        net_trust_file_lock();
        bool read = net_trust_load(&saved, (phone_dir + "/net_devices.cfg").c_str());
        net_trust_file_unlock();
        check(read && saved.devices.size() == 1 && saved.devices[0].granted == changed,
              "paired link: ... saved in the phone's paired list");
    }
    hosts_destroy(pump->hosts);
    delete pump->hosts;
    pump->hosts = new Hosts{};
    check(hosts_create(pump->hosts, phone_dir.c_str(), phone_info), "paired link: the phone starts again");
    check(pump->hosts->known.list.size() == 1 && pump->hosts->known.list[0].granted == changed,
          "paired link: ... and it is what HOME shows after a restart");
    check(pump_until_online(pump, true, 3.0) >= 0.0 && pump->hosts->known.list[0].granted == changed,
          "paired link: up again after the restart, the grant still the host's");
    // Changed while the phone was away: its next link's welcome says it.
    hosts_destroy(pump->hosts);
    delete pump->hosts;
    pump->hosts = nullptr;
    net_access_set_grants(pump->access, 0, before);
    for (int32_t i = 0; i < 50; i++)
    {
        NetAccessEvent event;
        while (net_access_poll(pump->access, &event))
        {
        }
        SDL_Delay(2);
    }
    pump->hosts = new Hosts{};
    check(hosts_create(pump->hosts, phone_dir.c_str(), phone_info), "paired link: the phone starts once more");
    start = now_seconds();
    while (now_seconds() - start < 3.0 && pump->hosts->known.list[0].granted != before)
    {
        pump_once(pump);
    }
    check(pump->hosts->known.list[0].granted == before,
          "paired link: a grant changed while the phone was away comes with the next link");

    // The host stops answering (frozen, unplugged; Andrés, 2026-12-17):
    // RECONNECTING after about a second, not REMOTE (bug 7: the beacon hasn't
    // vouched for it); OFFLINE once 30 s more have gone; ONLINE again soon
    // after it answers.
    check(pump_until_online(pump, true, 3.0) >= 0.0, "paired link: ONLINE before the host goes quiet");
    start = now_seconds();
    while (now_seconds() - start < 3.0 && !pump->hosts->known.list[0].reconnecting)
    {
        hosts_update(pump->hosts, now_seconds());   // (the phone only: the host isn't pumped)
        SDL_Delay(1);
    }
    took = now_seconds() - start;
    std::printf("paired link: RECONNECTING %.3f s after the host stopped answering\n", took);
    check(!pump->hosts->known.list[0].online && pump->hosts->known.list[0].reconnecting && took >= 0.8 && took <= 1.5,
          "paired link: a host that stops answering is RECONNECTING after about a second");
    check(!hosts_over_internet(pump->hosts, &pump->hosts->known.list[0]),
          "paired link: ... RECONNECTING, not REMOTE (its beacon hasn't said it's there)");
    bool steady = true;
    while (now_seconds() - start < NET_LINK_RECONNECTING_SECONDS && pump->hosts->known.list[0].reconnecting)
    {
        hosts_update(pump->hosts, now_seconds());
        SDL_Delay(5);
    }
    steady = now_seconds() - start >= NET_LINK_RECONNECTING_SECONDS - 0.5;
    while (now_seconds() - start < NET_LINK_RECONNECTING_SECONDS + 3.0 && pump->hosts->known.list[0].reconnecting)
    {
        hosts_update(pump->hosts, now_seconds());
        SDL_Delay(5);
    }
    took = now_seconds() - start;
    std::printf("paired link: OFFLINE %.3f s after the host stopped answering\n", took);
    check(steady && !pump->hosts->known.list[0].reconnecting && !pump->hosts->known.list[0].online &&
              !hosts_over_internet(pump->hosts, &pump->hosts->known.list[0]),
          "paired link: ... RECONNECTING for 30 s, then OFFLINE");
    took = pump_until_online(pump, true, 3.0);
    std::printf("paired link: ONLINE %.3f s after the host answered again\n", took);
    check(took >= 0.0 && took <= 1.6, "paired link: answering again, it is ONLINE within about a second");

    // FORGET on the host reaches the idle phone (bug 2): it forgets the host too.
    pump_for(pump, 0.3);
    net_access_remove_device(pump->access, 0);
    start = now_seconds();
    while (now_seconds() - start < 3.0 && !pump->hosts->known.list.empty())
    {
        pump_once(pump);
    }
    took = now_seconds() - start;
    std::printf("paired link: FORGET on the host reached the idle phone in %.3f s\n", took);
    check(pump->hosts->known.list.empty() && took < 1.0,
          "paired link: FORGET on the host reaches the idle phone, which forgets it too");
    pump_for(pump, 0.3);
    check(pair_lan(pump, address) && pump->hosts->pair.try_.step == NetPairStep::done, "paired link: paired again");
    pairing_back_to_list(pump->hosts);   // DONE
    pump_for(pump, 0.3);
}

// This phone's listener runs the whole time (bug 9): it answers LAN
// discovery as a piccoletto, piccolettos don't list each other, and a piccolo
// that picks it in its PAIR A DEVICE gets its code popped up here, types it,
// and ticks what the phone may use there.
static void listener_checks(const std::string& root)
{
    std::string dir = root + "/phone_listener";
    std::string piccolo_dir = root + "/piccolo_asks";
    check(host_fs_make_directories(dir.c_str()) && host_fs_make_directories(piccolo_dir.c_str()),
          "listener: folders");
    NetDeviceInfo info = device_info("SECOND PHONE", NetAppKind::piccoletto, 0, PHONE_USES);
    Hosts* phone = new Hosts{};
    // A port of the test's own (the real LAN's 25600 is never answered from a test).
    uint64_t seed = static_cast<uint64_t>(SDL_GetTicksNS());
    phone->discovery_port = static_cast<uint16_t>(33000 + seed % 8000);
    check(hosts_create(phone, dir.c_str(), &info) && phone->code.running && !phone->code.service.discovery_failed,
          "listener: up from the start, answering discovery");
    NetAddress at;
    check(net_address_from_text("127.0.0.1", phone->discovery_port, &at), "listener: its discovery address");
    // Asked as a piccolo asks the LAN: the reply says piccoletto, offers nothing.
    NetHost asker;
    check(net_host_create_client(&asker), "listener: an asker");
    check(net_host_discover_at(&asker, at), "listener: asked");
    NetDiscoveryReply reply;
    NetAddress listens;
    bool replied = false;
    double end = now_seconds() + 3.0;
    while (now_seconds() < end && !replied)
    {
        hosts_update(phone, now_seconds());
        NetEvent event;
        while (net_host_poll(&asker, &event))
        {
            if (event.type == NetEventType::discovered && std::strcmp(event.discovered.name, "SECOND PHONE") == 0)
            {
                reply = event.discovered;
                listens = event.address;
                replied = true;
            }
        }
        SDL_Delay(1);
    }
    check(replied && reply.kind == static_cast<uint8_t>(NetAppKind::piccoletto) && reply.offers == 0 &&
              reply.port == net_host_port(&phone->code.service.access.session.host),
          "listener: it answers discovery, a piccoletto at its listener's port");
    net_host_destroy(&asker);

    // Another piccoletto finds it but never lists it.
    NetAddress phone_listens = at;
    phone_listens.port = reply.port;
    Hosts* other = new Hosts{};
    NetDeviceInfo other_info = device_info("THIRD PHONE", NetAppKind::piccoletto, 0, PHONE_USES);
    std::string other_dir = root + "/phone_other";
    check(host_fs_make_directories(other_dir.c_str()) && hosts_create(other, other_dir.c_str(), &other_info),
          "listener: another piccoletto");
    bool found = false;
    end = now_seconds() + 3.0;
    while (now_seconds() < end && !found)
    {
        net_host_discover_at(&other->found.discovery, at);
        double step_end = now_seconds() + 0.1;
        while (now_seconds() < step_end)
        {
            hosts_update(phone, now_seconds());
            hosts_update(other, now_seconds());
            SDL_Delay(1);
        }
        found = net_discovery_list_find_address(&other->found.list, &phone_listens) >= 0;
    }
    bool listed = false;
    for (int32_t i = 0; i < hosts_listed_count(other); i++)
    {
        listed = listed || std::strcmp(hosts_listed(other, i)->name.c_str(), "SECOND PHONE") == 0;
    }
    check(found && !listed && hosts_unpaired_count(other) == 0,
          "listener: another piccoletto finds it but doesn't list it (piccolettos filter each other out)");
    hosts_destroy(other);
    delete other;

    // A piccolo picks it in PAIR A DEVICE: it asks (pair_ask), the phone pops
    // its code up, the piccolo's user types it and ticks GAMEPAD + REMOTE PLAY.
    NetKeypair piccolo_identity;
    check(net_identity_load_or_create((piccolo_dir + "/identity.cfg").c_str(), &piccolo_identity), "listener: a piccolo's identity");
    NetDeviceInfo piccolo_info = device_info("LIVING ROOM", NetAppKind::piccolo, NET_CAPS_ALL, NET_CAP_SHARE | NET_CAP_SETTINGS);
    NetClient* piccolo = new NetClient{};
    check(net_client_create(piccolo, &piccolo_identity, &piccolo_info, (piccolo_dir + "/devices.cfg").c_str()),
          "listener: the piccolo's client");
    check(net_client_connect(piccolo, phone_listens, true), "listener: the piccolo connects to pair");
    bool asked = false;
    bool paired = false;
    bool popped = false;
    end = now_seconds() + 10.0;
    while (now_seconds() < end && !(paired && phone->code.offer.done && phone->code.offer.done_there_known))
    {
        hosts_update(phone, now_seconds());
        popped = popped || pairing_request_up(phone);
        NetClientEvent event;
        while (net_client_poll(piccolo, &event))
        {
            if (event.type == NetClientEventType::code_needed)
            {
                asked = true;
            }
            if (event.type == NetClientEventType::ready && event.newly_paired && event.device >= 0)
            {
                paired = true;
                net_client_set_grants(piccolo, static_cast<uint32_t>(event.device), NET_CAP_GAMEPAD | NET_CAP_STREAM);   // its DONE
            }
        }
        if (asked && pairing_request_up(phone) && net_pair_code_valid(phone->code.offer.request_code))
        {
            check(net_client_enter_code(piccolo, phone->code.offer.request_code), "listener: the piccolo's user types the code");
            asked = false;
        }
        SDL_Delay(1);
    }
    check(popped, "listener: the request's code is up on the phone (PAIR pops it up)");
    check(paired, "listener: the piccolo paired with the phone");
    check(phone->code.offer.done && std::strcmp(phone->code.offer.done_info.name, "LIVING ROOM") == 0 &&
              phone->code.offer.done_there == (NET_CAP_GAMEPAD | NET_CAP_STREAM),
          "listener: the phone shows PAIRED WITH it and what it may use there");
    pump_until_known(phone, "LIVING ROOM");
    bool known = false;
    for (size_t i = 0; i < phone->known.list.size(); i++)
    {
        known = known || (phone->known.list[i].name == "LIVING ROOM" &&
                          phone->known.list[i].granted == (NET_CAP_GAMEPAD | NET_CAP_STREAM));
    }
    check(known, "listener: the piccolo is on the phone's HOME, with GAMEPAD and REMOTE PLAY");
    // Two more ask meanwhile: each has its turn, one when the other is over.
    NetAccessEvent ask;
    ask.type = NetAccessEventType::pairing_requested;
    std::snprintf(ask.code, sizeof(ask.code), "%s", "123456");
    for (uint32_t i = 0; i < 2; i++)
    {
        ask.peer = NET_MAX_PEERS - 1 - i;
        net_service_lock(&phone->code.service);
        net_pair_offer_take(&phone->code.offer, &ask, now_seconds());
        net_service_unlock(&phone->code.service);
    }
    check(!pairing_request_up(phone), "listener: a request waits behind PAIRED WITH");
    pairing_end_shown(phone);   // DONE
    check(phone->code.running, "listener: still up after DONE (discoverable)");
    check(pairing_request_up(phone) && phone->code.offer.request_peer == NET_MAX_PEERS - 1, "listener: DONE: the first one's turn");
    pairing_end_shown(phone);   // CANCEL
    check(pairing_request_up(phone) && phone->code.offer.request_peer == NET_MAX_PEERS - 2, "listener: CANCEL: the second one's turn");
    pairing_end_shown(phone);
    check(!pairing_request_up(phone), "listener: and no more");
    net_client_close(piccolo);
    for (int32_t i = 0; i < 50; i++)
    {
        hosts_update(phone, now_seconds());
        NetClientEvent event;
        while (net_client_poll(piccolo, &event))
        {
        }
        SDL_Delay(2);
    }
    net_client_destroy(piccolo);
    delete piccolo;
    net_keypair_wipe(&piccolo_identity);
    hosts_destroy(phone);
    delete phone;
}

// A controllers report from the host, as the connection hands it over.
static void controllers_report(Hosts* hosts, uint32_t id, int8_t port)
{
    NetControllers controllers;
    controllers.pad_ports[0] = port;
    uint8_t message[256];
    NetClientEvent event;
    event.type = NetClientEventType::message;
    event.data = message;
    event.size = net_settings_write_controllers(message, sizeof(message), id, &controllers);
    host_ports_message(hosts, &event);
}

// START's join tap (Andrés, 2026-12-17): a "no port" the host sent before it
// had our pad (a device back: the host puts its pad back on its port as it
// arrives) doesn't tap; the answer to the request sent behind our first pad
// does, once nothing contradicted it for a moment.
static void test_join_due()
{
    Hosts* hosts = new Hosts{};
    hosts->link.status = LinkStatus::ready;
    hosts->link.linked = 0;
    controllers_report(hosts, 1, -1);   // asked when connected: "no port"
    host_ports_update(hosts, 10.0);
    check(hosts->ports.controllers_known && hosts_pad_port(hosts) == 0, "join: the host said no port");
    check(!hosts_pad_join_due(hosts, 20.0), "join: a report from before our pad doesn't tap START");
    // Our first pad goes, with the request behind it (send_pad_locked).
    hosts->ports.pad_sent = true;
    hosts->ports.pad_request = 7;
    controllers_report(hosts, 0, -1);   // a push still from before
    host_ports_update(hosts, 20.0);
    check(!hosts_pad_join_due(hosts, 21.0), "join: nor a push that isn't the answer");
    // The answer says no port, then the push: back on its port.
    controllers_report(hosts, 7, -1);
    host_ports_update(hosts, 21.0);
    check(!hosts_pad_join_due(hosts, 21.0), "join: the answer, not yet (a push may follow)");
    controllers_report(hosts, 0, 1);
    host_ports_update(hosts, 21.1);
    check(!hosts_pad_join_due(hosts, 22.0) && hosts_pad_port(hosts) == 2, "join: back on its port, no tap");
    // Another connection: the answer says no port and stays so.
    hosts_forget_state(hosts);
    check(!hosts->ports.pad_sent && hosts->ports.report_fresh_at < 0.0, "join: a new connection starts over");
    hosts->ports.pad_sent = true;
    hosts->ports.pad_request = 9;
    controllers_report(hosts, 9, -1);
    host_ports_update(hosts, 30.0);
    check(!hosts_pad_join_due(hosts, 30.0 + HOSTS_JOIN_SETTLE_SECONDS * 0.5), "join: waits the settle");
    check(hosts_pad_join_due(hosts, 30.0 + HOSTS_JOIN_SETTLE_SECONDS), "join: then taps START");
    hosts->link.status = LinkStatus::idle;
    check(!hosts_pad_join_due(hosts, 40.0), "join: never without a connection");
    delete hosts;
}

static bool answer_ask(Pump* pump, bool accept)
{
    const NetAccessPeer* asking = net_access_guest_asking(pump->access, pump->asking_peer);
    return asking != nullptr && net_access_guest_answer(pump->access, pump->asking_peer, asking->key, accept);
}

// Joins `room` and waits until the host is asked, or the join ends.
static bool join_public(Pump* pump, const char* beacon_name, const BeaconRoomRecord* room)
{
    uint32_t asks = pump->asks;
    if (!hosts_set_guest_room(pump->hosts, beacon_name, room) || !hosts_connect(pump->hosts, HOSTS_GUEST))
    {
        return false;
    }
    double end = now_seconds() + 10.0;
    while (now_seconds() < end && pump->asks == asks && pump->hosts->link.status == LinkStatus::connecting)
    {
        pump_once(pump);
    }
    return pump->asks == asks + 1;
}

// A STREAM room of the public list (the beacon has it on the list only with
// WebRTC's signaling, which isn't here: the record is made by hand).
static void public_room_checks(Pump* pump, const char* beacon_name, const NetKeypair* host_identity)
{
    Hosts* hosts = pump->hosts;
    uint8_t owner[NET_GUEST_OWNER_KEY_SIZE];
    NetGuestLink link;
    BeaconRoomInfo info;
    std::snprintf(info.title, sizeof(info.title), "%s", "Lotus Racer");
    std::snprintf(info.core_name, sizeof(info.core_name), "%s", "lotus");
    check(net_guest_public_link_make(owner, &link) && net_access_public_open(pump->access, owner, &info, 1, 1),
          "public: the host's room opens");
    BeaconRoomRecord room;
    std::snprintf(room.room, sizeof(room.room), "%s", link.room);
    std::snprintf(room.token, sizeof(room.token), "%s", link.token);
    std::snprintf(room.name, sizeof(room.name), "%s", "LIVELY LYNX");
    room.meeting = link.meeting;
    room.info = info;
    room.info.player_seats = 1;
    room.info.spectator_seats = 1;
    net_guest_host_check(&link.meeting, host_identity->public_key, room.info.host_check);
    pump_for(pump, 0.5);   // (the host registers it)

    // Accepted, and only then.
    uint32_t left = 0;
    check(join_public(pump, beacon_name, &room), "public: the host is asked");
    check(std::strcmp(hosts_host(hosts, HOSTS_GUEST)->name.c_str(), "LIVELY LYNX") == 0, "public: named as the list names it");
    pump_for(pump, 1.0);
    check(hosts->link.status == LinkStatus::connecting && hosts_guest_asking(hosts, now_seconds(), &left) && left > 25 && left <= 30,
          "public: not in without an answer, and it says it waits");
    check(answer_ask(pump, true), "public: the host accepts");
    check(pump_until_link_done(pump) && hosts->link.status == LinkStatus::ready && hosts->link.linked == HOSTS_GUEST &&
              !hosts_guest_asking(hosts, now_seconds(), &left),
          "public: joined once accepted");
    hosts_clear_guest(hosts);
    pump_for(pump, 0.5);

    // Left while it waits: nobody is in.
    check(join_public(pump, beacon_name, &room), "public: asked again");
    hosts_clear_guest(hosts);
    pump_for(pump, 0.5);
    check(hosts->link.status == LinkStatus::idle && !hosts->guest.set, "public: CANCEL while it waits");

    // Another device where the listed one should be: it isn't joined nor asked.
    // (multitap-net then looks for the listed one through the signaling, which
    // isn't here: that is what it ends with.)
    BeaconRoomRecord other = room;
    other.info.host_check[0] ^= 1;
    check(!join_public(pump, beacon_name, &other) && hosts->link.status == LinkStatus::failed &&
              hosts_failure_text(hosts) != HOSTS_NO_TEXT,
          "public: a device that isn't the listed one");
    hosts_clear_guest(hosts);
    pump_for(pump, 0.5);

    // Refused.
    check(join_public(pump, beacon_name, &room) && answer_ask(pump, false),
          "public: the host refuses");
    check(pump_until_link_done(pump) && hosts->link.status == LinkStatus::failed &&
              hosts->link.refusal == NetClientRefusal::guest_refused && hosts_failure_text(hosts) != HOSTS_NO_TEXT,
          "public: refused, and why");
    hosts_clear_guest(hosts);
    net_access_public_close(pump->access);
    pump_for(pump, 0.25);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::printf("usage: piccoletto_hosts_test <scratch folder>\n");
        return 2;
    }
    std::string root = argv[1];
    test_join_due();
    std::string phone_dir = root + "/phone";
    std::string host_dir = root + "/host";
    check(host_fs_make_directories(phone_dir.c_str()) && host_fs_make_directories(host_dir.c_str()), "scratch folders");

    // The host: piccolo's side, pairing open.
    check(net_init(), "net_init");
    NetKeypair host_identity;
    std::string host_identity_path = host_dir + "/identity.cfg";
    std::string host_devices_path = host_dir + "/devices.cfg";
    check(net_identity_load_or_create(host_identity_path.c_str(), &host_identity), "host identity");
    NetDeviceInfo host_info = device_info("TEST HOST", NetAppKind::piccolo, NET_CAPS_ALL,
                                          NET_CAP_SHARE | NET_CAP_SETTINGS);
    uint16_t test_port = 0;
    NetAccess* access = open_test_host(&host_info, &host_identity, host_devices_path.c_str(), &test_port);
    check(access != nullptr, "host listens");
    if (access == nullptr)
    {
        return 1;
    }

    NetDeviceInfo phone_info = device_info("TEST PHONE", NetAppKind::piccoletto, 0, PHONE_USES);
    Hosts* hosts = new Hosts{};
    check(hosts_create(hosts, phone_dir.c_str(), &phone_info), "hosts_create");
    check(hosts->known.list.empty(), "nothing paired at first");

    // PAIR A DEVICE's glue (net/pairing.h), with no device: the steps are
    // multitap-net's (its net_pair_flow test); here what piccoletto keeps
    // around them: the follow's news, the paired host by its key, the
    // time-out from the press, the notice's words.
    {
        Pairing pairing;
        pairing.beacon = "a.beacon";
        pairing_reset(&pairing);
        check(pairing.pick.kind == PairPickKind::none && pairing_host_index(hosts) == -1 && pairing.beacon == "a.beacon",
              "pairing: reset is the list, the link's beacon stays");
        check(pairing_follow(hosts) == PairingFollowed::nothing && hosts->pair.try_.step == NetPairStep::list,
              "pairing: nothing to follow");
        check(!pairing_submit_code(hosts, "123456789", ""), "pairing: no code is taken while nothing asked for one");
        check(pairing_start_with_code(hosts, 200.0) && hosts->pair.try_.step == NetPairStep::typing &&
                  hosts->pair.try_.internet && hosts->pair.try_.host.name[0] == '\0',
              "pairing: ENTER A CODE types first");
        check(!pairing_start_with_code(hosts, 200.0), "pairing: ... once (a try runs)");
        check(!pairing_submit_code(hosts, "123", "") && hosts->pair.try_.step == NetPairStep::typing,
              "pairing: a code that isn't 9 digits doesn't go");
        // The device asks for its code, by name, after a code went out: wrong.
        NetClientEvent asked;
        asked.type = NetClientEventType::code_needed;
        asked.retry = true;
        std::snprintf(asked.host.name, sizeof(asked.host.name), "%s", "KITCHEN PC");
        pairing_take_event(hosts, &asked, 201.0);
        check(pairing_follow(hosts) == PairingFollowed::code_wrong && hosts->pair.try_.step == NetPairStep::typing &&
                  std::strcmp(hosts->pair.try_.host.name, "KITCHEN PC") == 0,
              "pairing: a wrong code is typed again, and now we know who");
        check(pairing_follow(hosts) == PairingFollowed::nothing, "pairing: ... told once");
        // 5 minutes from the press (typing included): PAIRING TIMED OUT (n4).
        pairing_expire(hosts, 200.0 + NET_PAIR_WAIT_SECONDS - 1.0);
        check(pairing_waiting(hosts) && pairing_follow(hosts) == PairingFollowed::nothing, "pairing: still typing before it ends");
        pairing_expire(hosts, 200.0 + NET_PAIR_WAIT_SECONDS);
        check(!pairing_waiting(hosts) && pairing_follow(hosts) == PairingFollowed::failed &&
                  hosts->pair.try_.notice == NetPairNotice::timed_out && hosts_pair_notice_text(hosts) == Str::net_pair_timed_out,
              "pairing: after the wait from the press it gives up, timed out");
        // Refused by a host that still lists this phone: REMOVE THIS PHONE ON IT FIRST.
        check(pairing_start_with_code(hosts, 300.0) && hosts->pair.try_.notice == NetPairNotice::none,
              "pairing: a new try forgets the last notice");
        NetClientEvent refused;
        refused.type = NetClientEventType::refused;
        refused.refusal = NetClientRefusal::unknown_host;
        pairing_take_event(hosts, &refused, 301.0);
        check(pairing_follow(hosts) == PairingFollowed::failed && hosts_pair_notice_text(hosts) == Str::net_pair_remove_first,
              "pairing: refused by a host that still lists us: remove it there first");
        check(hosts_refusal_text(NetClientRefusal::pairing_closed) == Str::net_refused_pairing_closed &&
                  hosts_refusal_text(NetClientRefusal::none) == HOSTS_NO_TEXT,
              "pairing: a refusal's words by its key");
        // Paired: done, the new host held by its key.
        check(pairing_start_with_code(hosts, 400.0), "pairing: another try");
        KnownHost known_a;
        known_a.key[0] = 1;
        KnownHost known_b;
        known_b.key[0] = 2;
        hosts->known.list.push_back(known_a);
        hosts->known.list.push_back(known_b);
        NetClientEvent ready;
        ready.type = NetClientEventType::ready;
        ready.newly_paired = true;
        ready.host_key[0] = 2;
        pairing_take_event(hosts, &ready, 401.0);
        check(hosts->pair.try_.step == NetPairStep::done && pairing_host_index(hosts) == 1 &&
                  pairing_follow(hosts) == PairingFollowed::nothing,
              "pairing: paired is done");
        pairing_expire(hosts, 400.0 + NET_PAIR_WAIT_SECONDS);
        check(hosts->pair.try_.step == NetPairStep::done, "pairing: done never times out");
        // The list changes before DONE: the new host is found by its key.
        KnownHost newcomer;
        newcomer.key[0] = 3;
        hosts->known.list.insert(hosts->known.list.begin(), newcomer);
        check(pairing_host_index(hosts) == 2, "pairing: the new host is found by its key after the list moved");
        hosts->known.list.erase(hosts->known.list.begin() + 2);
        check(pairing_host_index(hosts) == -1, "pairing: a host forgotten before DONE is none");
        hosts->known.list.clear();
        // Which hosts HOME may call REMOTE (hosts_over_internet; Andrés,
        // 2026-12-17: REMOTE only once it answers through the beacon).
        {
            KnownHost away;        // paired, not on the LAN now, the beacon hasn't said it's there
            KnownHost present;     // its beacon says it's registered there
            present.remote = true;
            KnownHost nobody;      // (a browser) the last try found nobody
            nobody.unreachable = true;
            check(hosts->paired.running, "remote: the paired links run on the LAN");
            check(!hosts_over_internet(hosts, &away), "remote: a host not ONLINE that the beacon hasn't vouched for is OFFLINE");
            check(hosts_over_internet(hosts, &present), "remote: one its beacon says is there is REMOTE");
            // A browser: no LAN, no presence: REMOTE until a try finds nobody.
            bool was_ok = hosts->ok;
            bool was_running = hosts->paired.running;
            hosts->ok = true;
            hosts->paired.running = false;
            check(hosts_over_internet(hosts, &away), "remote (browser): a paired host is met through its beacon");
            check(!hosts_over_internet(hosts, &nobody), "remote (browser): one the last try found nobody at is OFFLINE");
            hosts->ok = false;
            check(!hosts_over_internet(hosts, &away), "remote (browser): with networking down none is");
            hosts->ok = was_ok;
            hosts->paired.running = was_running;
        }
        // Back to the list (DONE, CANCEL).
        pairing_back_to_list(hosts);
        check(hosts->pair.try_.step == NetPairStep::list && !hosts->pair.try_.internet && pairing_host_index(hosts) == -1,
              "pairing: back to the list");
        hosts->pair.try_ = NetPairTry{};

        // PAIR's selection is held by what it is: the list moving under it
        // neither changes the device picked nor turns ENTER A CODE into one.
        const char* const addresses[3] = {"10.0.0.1", "10.0.0.2", "10.0.0.3"};
        for (int32_t i = 0; i < 3; i++)
        {
            hosts->found.list.found[i] = NetFoundDevice{};
            check(net_address_from_text(addresses[i], static_cast<uint16_t>(1001 + i), &hosts->found.list.found[i].address), "pick: an address");
        }
        hosts->found.list.count = 3;
        PairPick second = pairing_pick_at(hosts, 1);
        PairPick code = pairing_pick_at(hosts, 3);
        check(second.kind == PairPickKind::device && code.kind == PairPickKind::code &&
                  pairing_pick_at(hosts, 4).kind == PairPickKind::none && pairing_pick_at(hosts, -1).kind == PairPickKind::none,
              "pick: a device, ENTER A CODE after the last one, nothing elsewhere");
        // A device already paired is listed (PAIRED) but can't be picked; HOME's "+" leaves it out.
        hosts->found.list.found[2].paired = true;
        PairPick paired = pairing_pick_at(hosts, 2);
        check(hosts_listed_count(hosts) == 3 && hosts_unpaired_count(hosts) == 2 && paired.kind == PairPickKind::none &&
                  pairing_pick_at(hosts, 3).kind == PairPickKind::code,
              "pick: a paired device is listed, not pickable, not counted as unpaired");
        hosts->found.list.found[2].paired = false;
        hosts->found.list.found[0] = hosts->found.list.found[1];   // the first device left: the others move up
        hosts->found.list.found[1] = hosts->found.list.found[2];
        hosts->found.list.count = 2;
        check(pairing_pick_row(hosts, &second) == 0, "pick: the device picked is found on its new row");
        check(pairing_pick_row(hosts, &code) == 2, "pick: ENTER A CODE stays ENTER A CODE");
        hosts->found.list.count = 1;
        hosts->found.list.found[0] = hosts->found.list.found[1];
        check(pairing_pick_row(hosts, &second) == -1, "pick: a device that left is no longer picked");
        hosts->found.list.count = 0;

        // A host leaving the list (FORGET): what holds another host by its
        // place follows it, so a connection running never ends up on the
        // wrong host; the guest link's host isn't in the list. (FORGET's own
        // connection is multitap-net's: net_client_unpair_when_reachable.)
        hosts->link.linked = 3;
        known_hosts_removed(hosts, 1);
        check(hosts->link.linked == 2, "forget: hosts after the one that left move up");
        known_hosts_removed(hosts, 2);
        check(hosts->link.linked == -1 && hosts->link.status == LinkStatus::idle,
              "forget: a connection to the host that left is closed");
        // HOME's list by name, whatever its case; the last one connected is
        // the first shown, else the first by name.
        std::vector<KnownHost> kept = hosts->known.list;
        SettingsFile kept_info = hosts->known.info;
        hosts->known.list.clear();
        const char* const NAMES[4] = {"tv", "Desk", "attic", "desk"};
        for (uint8_t i = 0; i < 4; i++)
        {
            KnownHost named;
            std::memset(named.key, i + 1, NET_KEY_SIZE);
            named.name = NAMES[i];
            hosts->known.list.push_back(named);
        }
        int32_t order[8] = {};
        check(hosts_by_name(hosts, order, 8) == 4 && order[0] == 2 && order[1] == 1 && order[2] == 3 && order[3] == 0,
              "by name: attic, Desk, desk, tv");
        settings_file_remove(&hosts->known.info, "last", "host");
        check(hosts_first_shown(hosts) == 2, "first shown: none connected yet, the first by name");
        known_hosts_set_last(hosts, &hosts->known.list[3]);
        check(hosts_first_shown(hosts) == 3, "first shown: the last one connected");
        known_hosts_forget_info(hosts, hosts->known.list[3].key);
        check(hosts_first_shown(hosts) == 2, "first shown: forgotten, the first by name again");
        hosts->known.list = kept;
        hosts->known.info = kept_info;

        hosts->link.linked = HOSTS_GUEST;
        known_hosts_removed(hosts, 0);
        check(hosts->link.linked == HOSTS_GUEST, "forget: the guest link's host isn't in the list");
        hosts->link.linked = -1;
    }

    // A guest link: the host at HOSTS_GUEST, outside the paired list, never saved.
    check(!hosts_set_guest(hosts, "https://beacon.get-piccolo.app/join/7hqelxhbgx2e4#abcdefghijklmnopqrstuvwxyz"),
          "a link whose room doesn't match its token isn't taken");
    check(hosts_set_guest(hosts, "piccoletto://join/7hqelxhbgx2e3?t=abcdefghijklmnopqrstuvwxyz&b=my.beacon"),
          "a guest link from Android's intent");
    check(hosts_guest_is(hosts, "https://get-piccolo.app/play/piccoletto/#join=7hqelxhbgx2e3.abcdefghijklmnopqrstuvwxyz"),
          "the same guest link in another form is the one set");
    check(!hosts_guest_is(hosts, "piccoletto://pair/not-a-guest-link"), "something else isn't");
    const KnownHost* guest = hosts_host(hosts, HOSTS_GUEST);
    check(guest != nullptr && (guest->granted & NET_CAP_STREAM) != 0 && hosts->guest.beacon == "my.beacon",
          "its host may stream, through the link's beacon");
    check(hosts->known.list.empty() && !host_fs_exists((phone_dir + "/net_devices.cfg").c_str()), "nothing paired or saved");
    hosts_clear_guest(hosts);
    check(hosts_host(hosts, HOSTS_GUEST) == nullptr, "cleared");
    check(!hosts_guest_is(hosts, "piccoletto://join/7hqelxhbgx2e3?t=abcdefghijklmnopqrstuvwxyz&b=my.beacon"),
          "no guest link is set once cleared");
    check(hosts_set_guest(hosts, "https://get-piccolo.app/play/piccoletto/#join=7hqelxhbgx2e3.abcdefghijklmnopqrstuvwxyz") &&
              hosts->guest.beacon.empty(),
          "piccoletto web's hash, the default beacon");
    hosts_clear_guest(hosts);
    // What the page's JOIN hands open_link: the address's '#' as it was (the
    // join page's "Play in the browser"), in either case.
    check(hosts_set_guest(hosts, "#join=7hqelxhbgx2e3.abcdefghijklmnopqrstuvwxyz") && hosts->guest.beacon.empty(),
          "the page's JOIN: its '#join=room.token'");
    hosts_clear_guest(hosts);
    check(hosts_set_guest(hosts, "#JOIN=7HQELXHBGX2E3.ABCDEFGHIJKLMNOPQRSTUVWXYZ"), "... typed in capitals");
    hosts_clear_guest(hosts);
    check(!hosts_set_guest(hosts, "#join=7hqelxhbgx2e3.abcdefghijklmnopqrstuvwxy") &&
              net_guest_link_looks_like("#join=7hqelxhbgx2e3.abcdefghijklmnopqrstuvwxy"),
          "a token cut short isn't taken, but is a guest link (open_link says so)");
    Pump pump;
    pump.hosts = hosts;
    pump.access = access;

    NetAddress address;
    check(net_address_from_text("127.0.0.1", test_port, &address), "the test host's address");

    // The host pops its code up; the phone's user types it (pair_lan).
    char code[NET_PAIR_CODE_DIGITS + 1];

    // The host takes no new devices: it says so, and the try ends with its words.
    access->accept_pairing = false;
    NetFoundDevice found = found_device(address);
    check(pairing_start_with_device(hosts, &found, now_seconds()) && pairing_waiting(hosts) &&
              std::strcmp(hosts->pair.try_.host.name, "TEST HOST") == 0,
          "pair starts, named as the list does");
    check(pump_until_pair_done(&pump) && pairing_follow(hosts) == PairingFollowed::failed &&
              hosts->pair.try_.notice == NetPairNotice::refused &&
              hosts->pair.try_.refusal == NetClientRefusal::pairing_closed &&
              hosts_pair_notice_text(hosts) == Str::net_refused_pairing_closed,
          "no new devices on the host");
    access->accept_pairing = true;
    pump_for(&pump, 0.25);   // that connection gone

    // Typed wrong once: the host shows a new code and asks again; the right
    // one pairs.
    pump.wrong_once = true;
    pump.requests = 0;
    check(pair_lan(&pump, address), "pair starts");
    check(hosts->pair.try_.step == NetPairStep::done && hosts->pair.try_.newly_paired, "paired");
    check(pump.requests == 2 && pump.last_code != pump.first_code && pairing_follow(hosts) == PairingFollowed::code_wrong,
          "a wrong code: the host shows a new one");
    check(hosts->known.list.size() == 1 && pairing_host_index(hosts) == 0, "one paired host");
    if (!hosts->known.list.empty())
    {
        check(hosts->known.list[0].name == "TEST HOST", "the host's name");
        check(hosts->known.list[0].address.port == test_port, "its address kept");
        check(hosts->known.list[0].granted == NET_CAP_GAMEPAD, "what the host ticked: GAMEPAD");
        check(hosts->known.list[0].kind == NetAppKind::piccolo, "its kind");
    }
    pairing_back_to_list(hosts);   // DONE

    // Connecting again as a paired phone (no code), still GAMEPAD only.
    double listed_end = now_seconds() + 5.0;
    while (now_seconds() < listed_end && access->paired.trust.devices.size() != 1)
    {
        pump_once(&pump);
    }
    check(access->paired.trust.devices.size() == 1, "the host lists the phone");
    check(hosts_connect(hosts, 0), "connect starts");
    check(pump_until_link_done(&pump) && hosts->link.status == LinkStatus::ready, "connected as a paired phone");
    double port_end = now_seconds() + 5.0;
    while (now_seconds() < port_end && !(hosts->link.has_stats && hosts_pad_port(hosts) == 1))
    {
        pump_once(&pump);
    }
    check(hosts->link.has_stats, "the ping while connected");
    check(hosts_pad_link(hosts).state == LinkShown::ready, "the status shows the ping");
    check(hosts_pad_port(hosts) == 1, "the pad's port from the host's controllers");

    // The pad: A and START held reach the host as a RetroPad.
    RetroPad pad;
    retropad_press(&pad, RetroPadButton::a);
    retropad_press(&pad, RetroPadButton::start);
    uint16_t expected = static_cast<uint16_t>((1u << 8) | (1u << 3));
    double pad_end = now_seconds() + 5.0;
    for (int32_t i = 0; i < 20 || (now_seconds() < pad_end && !(pump.retropads > 0 && pump.last_buttons == expected)); i++)
    {
        hosts_send_pad(hosts, &pad);
        pump_once(&pump);
    }
    check(pump.retropads > 0 && pump.last_buttons == expected, "the RetroPad reaches the host");
    check(hosts->speed.running || hosts->known.list[0].measured, "the speed test at gamepad level too");
    end_wait(&pump, 60.0);
    check(!hosts->speed.running && hosts->known.list[0].measured, "it ends at gamepad level");
    hosts_disconnect(hosts);
    check(hosts_pad_port(hosts) == 0, "no port once left");
    check(hosts_pad_link(hosts).state == LinkShown::offline, "offline once left");

    // The host grants more: the next connection brings it; HOME's refresh
    // (hosts_measure) measures again while connected.
    if (access->paired.trust.devices.size() == 1)
    {
        net_access_set_grants(access, 0, NET_CAPS_ALL);
    }
    // Left while still connecting, and back right away: the connection that
    // was closed reports its end later, and that isn't the new one failing.
    check(hosts_connect(hosts, 0), "connect");
    hosts_disconnect(hosts);
    check(hosts_connect(hosts, 0), "connect again right away");
    check(pump_until_link_done(&pump) && hosts->link.status == LinkStatus::ready,
          "connected again (the closed connection's refusal isn't the new one's)");
    check(!hosts->known.list.empty() && hosts->known.list[0].granted == PHONE_USES,
          "what the host grants, as far as the phone uses it");
    check(!hosts->speed.running, "measured once per run: not again on its own");
    speed_results_reset(&pump);
    check(hosts_measure(hosts, 0) && hosts->speed.running, "the speed test runs when asked");
    end_wait(&pump, 60.0);
    check(!hosts->speed.running, "the speed test ends");
    // What it got (kept), and each step's result told to the host (its
    // SETTINGS > NETWORK).
    check_speeds(&pump, "speeds measured");
    uint32_t saved_down = hosts->known.list.empty() ? 0 : hosts->known.list[0].down_kbps;
    uint32_t saved_up = hosts->known.list.empty() ? 0 : hosts->known.list[0].up_kbps;

    // The host changes what it grants while we're connected: told at once.
    if (access->paired.trust.devices.size() == 1)
    {
        net_access_set_grants(access, 0, NET_CAP_GAMEPAD);
    }
    check(pump_until_granted(&pump, NET_CAP_GAMEPAD) && hosts->link.status == LinkStatus::ready, "less arrives live");
    if (access->paired.trust.devices.size() == 1)
    {
        net_access_set_grants(access, 0, NET_CAPS_ALL);
    }
    check(pump_until_granted(&pump, PHONE_USES) && hosts->link.status == LinkStatus::ready, "more arrives live");

    // REMOTE PLAY: the stream is asked for (with its tuning), a frame arrives
    // exact, it stops.
    NetStreamTuning tuning;
    tuning.delay = NetStreamDelay::automatic;
    hosts_set_stream_tuning(hosts, &tuning);
    hosts_stream_start(hosts);
    double stream_end = now_seconds() + 5.0;
    while (now_seconds() < stream_end && !pump.streaming)
    {
        pump_once(&pump);
    }
    check(pump.streaming && pump.stream_flags == (NET_STREAM_WANT_VIDEO | NET_STREAM_WANT_AUDIO),
          "stream_start reaches the host (video and audio)");
    std::vector<uint8_t> sent;
    std::vector<uint8_t> got;
    uint32_t width = 0;
    uint32_t height = 0;
    FramePixelFormat format = FramePixelFormat::xrgb8888;
    uint32_t frame = 0;
    NetStreamInfo info;
    bool exact = false;
    // Each frame waits for the phone by time, not by a count of frames (a
    // loaded machine runs fewer); one lost on the way (the stream is
    // unreliable, and ENet drops unreliable packets when the round trip jumps)
    // is sent again, as piccolo's next frame would come.
    for (uint32_t n = 1; n <= 10 && pump.streaming; n++)
    {
        stream_picture(&sent, n);
        bool taken = false;
        for (int32_t send = 0; send < 3 && !taken; send++)
        {
            host_stream_frame(&pump, n, &sent);
            double frame_end = now_seconds() + 0.5;
            while (now_seconds() < frame_end && !taken)
            {
                pump_once(&pump);
                if (hosts_take_frame(hosts, &got, &width, &height, &format, &frame, &info))
                {
                    exact = frame == n && width == STREAM_WIDTH && height == STREAM_HEIGHT &&
                            format == FramePixelFormat::rgb565 && got.size() == sent.size() &&
                            std::memcmp(got.data(), sent.data(), sent.size()) == 0 &&
                            info.aspect > 1.333 && info.aspect < 1.334;   // (sent as text)
                    taken = true;
                }
            }
        }
    }
    check(exact, "the host's frames arrive exact, with their stream_info");
    check(hosts_game_running(hosts) == 1, "a game runs (game_state)");
    NetStreamTuning applied;
    check(pump.tuning_asked == NetStreamDelay::automatic && hosts_stream_tuning_result(hosts, &applied) &&
              applied.delay_ms == 7,
          "stream_tuning asked for AUTO; the host's 7 ms read back");
    // HEADLESS MODE while streaming: granted, then given back.
    check(hosts_streaming(hosts), "streaming");
    hosts_go_headless(hosts, true);
    double headless_end = now_seconds() + 5.0;
    while (now_seconds() < headless_end && !hosts->stream.headless_on)
    {
        pump_once(&pump);
    }
    check(pump.headless && hosts->stream.headless_on && hosts->stream.headless_yours, "HEADLESS MODE: the host's state, this phone's");
    hosts_go_headless(hosts, false);
    headless_end = now_seconds() + 5.0;
    while (now_seconds() < headless_end && hosts->stream.headless_on)
    {
        pump_once(&pump);
    }
    check(!pump.headless && !hosts->stream.headless_on, "HEADLESS MODE: given back");
    NetClientStreamStats stream_stats;
    hosts_stream_stats(hosts, &stream_stats);
    check(stream_stats.frames >= 9 && stream_stats.audio_samples >= 9 * 64, "frames and audio counted");
    hosts_stream_stop(hosts);
    stream_end = now_seconds() + 5.0;
    while (now_seconds() < stream_end && pump.streaming)
    {
        pump_once(&pump);
    }
    check(!pump.streaming, "stream_stop reaches the host");

    // DEVICES (FULL): the host's list, a pad moved to port 3, the new list.
    NetDevice host_pad;
    host_pad.controller = 4;
    host_pad.device = 0;
    host_pad.kind = NetDeviceKind::gamepad;
    host_pad.ports = 1;
    host_pad.owner = NetDeviceOwner::host;
    host_pad.name = "8BITDO SN30 1";
    NetDevice phone = host_pad;
    phone.controller = 9;
    phone.kind = NetDeviceKind::network;
    phone.ports = 2;
    phone.owner = NetDeviceOwner::yours;
    phone.name = "TEST PHONE 1";
    pump.devices.push_back(host_pad);
    pump.devices.push_back(phone);
    hosts_request_devices(hosts);
    double devices_end = now_seconds() + 5.0;
    while (now_seconds() < devices_end && !hosts->ports.devices_known)
    {
        pump_once(&pump);
    }
    check(hosts->ports.devices_known && hosts->ports.devices.size() == 2 && hosts->ports.devices[0].name == "8BITDO SN30 1" &&
              hosts->ports.devices[1].owner == NetDeviceOwner::yours && hosts->ports.devices[1].ports == 2,
          "DEVICES: the host's list arrives");
    if (hosts->ports.devices.size() == 2)
    {
        hosts_move_device(hosts, &hosts->ports.devices[0], 2);
    }
    devices_end = now_seconds() + 5.0;
    while (now_seconds() < devices_end && !(hosts->ports.devices.size() == 2 && hosts->ports.devices[0].ports == 4))
    {
        pump_once(&pump);
    }
    check(hosts->ports.devices.size() == 2 && hosts->ports.devices[0].ports == 4, "DEVICES: a pad moved to port 3, the new list");
    hosts_disconnect(hosts);
    check(!hosts->ports.devices_known && hosts->ports.devices.empty(), "DEVICES: the list goes when leaving");

    ready_after_leaving(&pump);

    // Discovery: the host answers at its last address, so it's online.
    double end = now_seconds() + 5.0;
    while (now_seconds() < end && !(hosts->known.list.size() == 1 && hosts->known.list[0].online))
    {
        pump_once(&pump);
    }
    check(hosts->known.list.size() == 1 && hosts->known.list[0].online, "online through discovery");
    // (Only ours: a real host on the default port may answer the broadcast too.)
    bool offered = false;
    for (int32_t i = 0; i < hosts_unpaired_count(hosts); i++)
    {
        offered = offered || hosts_unpaired(hosts, i)->address.port == test_port;
    }
    check(!offered, "a paired host isn't offered for pairing");

    // What was saved comes back.
    hosts_destroy(hosts);
    delete hosts;
    hosts = new Hosts{};
    pump.hosts = hosts;
    check(hosts_create(hosts, phone_dir.c_str(), &phone_info), "hosts_create again");
    check(hosts->known.list.size() == 1 && hosts->known.list[0].granted == PHONE_USES &&
              hosts->known.list[0].address.port == test_port,
          "paired host, what it grants and its address kept");

    // (Nothing to save when both directions lost too much at the first rate.)
    check(hosts->known.list.size() == 1 && ((saved_down == 0 && saved_up == 0) ||
                                       (hosts->known.list[0].down_kbps == saved_down && hosts->known.list[0].up_kbps == saved_up)),
          "speeds kept");

    // HOME's refresh: not connected, so it connects, measures and leaves.
    end = now_seconds() + 5.0;
    while (now_seconds() < end && !(hosts->known.list.size() == 1 && hosts->known.list[0].online))
    {
        pump_once(&pump);
    }
    speed_test_interrupted(&pump, phone_dir);
    speed_results_reset(&pump);
    check(hosts_measure(hosts, 0), "refresh starts");
    check(hosts_measuring(hosts, 0), "measuring");
    end = now_seconds() + 60.0;
    while (now_seconds() < end && hosts_measuring(hosts, 0))
    {
        pump_once(&pump);
    }
    check(!hosts_measuring(hosts, 0), "refresh ends");
    check_speeds(&pump, "refresh measured");
    double left_end = now_seconds() + 5.0;
    while (now_seconds() < left_end && hosts->link.status != LinkStatus::idle)
    {
        pump_once(&pump);
    }
    check(hosts->link.status == LinkStatus::idle, "refresh left once done");

    // A second paired device whose last address is a long IPv6 one.
    ghost_host(&pump, phone_dir, access, address);

    // The paired link: no mode open, the host's FORGET, grants and presence
    // reach the phone (bugs 2, 3, 7).
    paired_link_checks(&pump, phone_dir, &phone_info, address);
    hosts = pump.hosts;

    // FORGET with the host online: it's told and forgets this phone too.
    end = now_seconds() + 5.0;
    while (now_seconds() < end && !(hosts->known.list.size() == 1 && hosts->known.list[0].online))
    {
        pump_once(&pump);
    }
    hosts_forget(hosts, 0);
    end = now_seconds() + 5.0;
    while (now_seconds() < end && !(hosts->known.list.empty() && access->paired.trust.devices.empty()))
    {
        pump_once(&pump);
    }
    check(hosts->known.list.empty(), "forgotten here");
    check(access->paired.trust.devices.empty(), "forgotten on the host too");

    // Paired again; the host unpairs the phone while it's connected.
    pump_for(&pump, 0.25);
    // Ticked GAMEPAD and REMOTE PLAY this time: PAIR shows and keeps both.
    pump.grant = NET_CAP_GAMEPAD | NET_CAP_STREAM;
    check(pair_lan(&pump, address) && hosts->pair.try_.step == NetPairStep::done, "paired again");
    pairing_back_to_list(hosts);   // DONE
    // The list was rebuilt: the host still answering discovery is paired,
    // not offered for pairing until its next reply, and online as soon as its
    // paired link is up (a moment).
    end = now_seconds() + 2.0;
    while (now_seconds() < end && !(hosts->known.list.size() == 1 && hosts->known.list[0].online))
    {
        pump_once(&pump);
    }
    {
        bool still_offered = false;
        for (int32_t i = 0; i < hosts_unpaired_count(hosts); i++)
        {
            still_offered = still_offered || hosts_unpaired(hosts, i)->address.port == test_port;
        }
        check(!still_offered && hosts->known.list.size() == 1 && hosts->known.list[0].online,
              "paired again: online within a moment, no longer offered for pairing");
    }
    check(hosts->known.list.size() == 1 && hosts->known.list[0].granted == (NET_CAP_GAMEPAD | NET_CAP_STREAM),
          "given REMOTE PLAY: the phone keeps it");
    pump.grant = NET_CAP_GAMEPAD;
    check(hosts_connect(hosts, 0) && pump_until_link_done(&pump) && hosts->link.status == LinkStatus::ready, "connected");
    listed_end = now_seconds() + 5.0;
    while (now_seconds() < listed_end && access->paired.trust.devices.size() != 1)
    {
        pump_once(&pump);
    }
    check(access->paired.trust.devices.size() == 1, "the host lists it again");
    if (access->paired.trust.devices.size() == 1)
    {
        net_access_remove_device(access, 0);
    }
    end = now_seconds() + 5.0;
    while (now_seconds() < end && !hosts->known.list.empty())
    {
        pump_once(&pump);
    }
    check(hosts->known.list.empty(), "unpaired by the host: gone here too");
    hosts_destroy(hosts);
    delete hosts;

    // Across the internet: a beacon here, the host registered with it; the
    // host shows a code (GENERATE PAIRING CODE), a new phone types it (ENTER
    // A CODE).
    BeaconServer* beacon_server = new BeaconServer{};
    BeaconNet* beacon_net = new BeaconNet{};
    BeaconServerConfig beacon_config;
    check(beacon_server_create(beacon_server, &beacon_config, beacon_now_ms()), "beacon starts");
    uint16_t beacon_port = 0;
    for (uint16_t attempt = 0; attempt < 20 && beacon_port == 0; attempt++)
    {
        uint16_t port = static_cast<uint16_t>(42000 + (beacon_now_ms() % 9000) + attempt * 2);   // its NAT check: port + 1
        if (beacon_net_open(beacon_net, "::", port, static_cast<uint16_t>(port + 1), -1))
        {
            beacon_port = port;
        }
    }
    check(beacon_port != 0, "beacon listens");
    char beacon_name[32];
    std::snprintf(beacon_name, sizeof(beacon_name), "127.0.0.1:%u", static_cast<unsigned>(beacon_port));
    NetAddress beacon_address;
    check(net_address_from_text("127.0.0.1", beacon_port, &beacon_address), "beacon address");
    net_access_set_beacon(access, &beacon_address, 1);
    pump.beacon_server = beacon_server;
    pump.beacon_net = beacon_net;

    std::string link = net_pair_link(host_identity.public_key, beacon_name);
    std::string link_beacon;
    check(hosts_link_beacon(link.c_str(), &link_beacon) && link_beacon == beacon_name &&
              !hosts_link_beacon("192.168.1.20", &link_beacon),
          "a link's beacon is read (kept for links to come)");
    std::string internet_dir = root + "/phone_internet";
    check(host_fs_make_directories(internet_dir.c_str()), "the second phone's folder");
    hosts = new Hosts{};
    pump.hosts = hosts;
    NetDeviceInfo internet_info = device_info("INTERNET PHONE", NetAppKind::piccoletto, 0, PHONE_USES);
    check(hosts_create(hosts, internet_dir.c_str(), &internet_info), "hosts_create (second phone)");
    pump_for(&pump, 0.3);
    check(net_access_show_code(access, NET_CAP_GAMEPAD | NET_CAP_STREAM, code), "the host shows a code");
    check(pairing_start_with_code(hosts, now_seconds()) && !pairing_submit_code(hosts, "123", beacon_name),
          "ENTER A CODE: a code that isn't 9 digits doesn't go");
    check(pairing_submit_code(hosts, code, beacon_name) && hosts->pair.try_.step == NetPairStep::checking,
          "the phone's user types it");
    end = now_seconds() + 10.0;
    while (now_seconds() < end && pairing_waiting(hosts))
    {
        pump_once(&pump);
    }
    check(hosts->pair.try_.step == NetPairStep::done && hosts->known.list.size() == 1 && pairing_host_index(hosts) == 0,
          "paired across the internet");
    pairing_back_to_list(hosts);   // DONE
    if (hosts->known.list.size() == 1)
    {
        check(hosts->known.list[0].granted == (NET_CAP_GAMEPAD | NET_CAP_STREAM), "the shown code's ticks");
        check(hosts->known.list[0].beacon == beacon_name, "the beacon kept");
        check(hosts->known.list[0].address.port == 0, "no LAN address");
        check(hosts->known.list[0].internet, "reachable through the beacon");
    }
    pump_for(&pump, 0.25);
    check(hosts_connect(hosts, 0), "connect through the beacon");
    end = now_seconds() + 10.0;
    while (now_seconds() < end && hosts->link.status == LinkStatus::connecting)
    {
        pump_once(&pump);
    }
    check(hosts->link.status == LinkStatus::ready && via_beacon(hosts), "connected across the internet");
    hosts_disconnect(hosts);

    public_room_checks(&pump, beacon_name, &host_identity);

    // A host last met on the LAN that doesn't answer there (the phone left
    // home): tried at its LAN address, then through the beacon.
    if (hosts->known.list.size() == 1)
    {
        check(net_address_from_text("127.0.0.1", 9, &hosts->known.list[0].address), "a LAN address nobody answers");
        hosts->known.list[0].internet = false;
        hosts->known.list[0].online = false;
    }
    pump_for(&pump, 0.25);
    check(hosts_connect(hosts, 0), "connect: the LAN first");
    check(hosts->link.connecting_to.port == 9 || hosts->link.connect_pending, "tried at the LAN address");
    end = now_seconds() + 30.0;
    while (now_seconds() < end && hosts->link.status == LinkStatus::connecting)
    {
        pump_once(&pump);
    }
    check(hosts->link.lan_failed, "no answer on the LAN");
    check(hosts->link.status == LinkStatus::ready && via_beacon(hosts), "then connected through the beacon");
    hosts_disconnect(hosts);
    hosts_destroy(hosts);
    delete hosts;
    hosts = new Hosts{};
    pump.hosts = hosts;
    check(hosts_create(hosts, internet_dir.c_str(), &internet_info), "hosts_create again (second phone)");
    check(hosts->known.list.size() == 1 && hosts->known.list[0].beacon == beacon_name, "the beacon saved");

    // GENERATE PAIRING CODE typed by a piccolo whose user never ticks (never
    // presses DONE): PAIR doesn't wait for it forever.
    code_typed_never_ticked(&pump, root, beacon_name, &beacon_address);

    // The phone's own GENERATE PAIRING CODE: a piccolo elsewhere (a client
    // here, as piccolo's FILE TRANSFER connection is) types it in its ENTER A
    // CODE; paired, it ticks last: REMOTE PLAY.
    std::string other_dir = root + "/other_host";
    check(host_fs_make_directories(other_dir.c_str()), "the other piccolo's folder");
    NetKeypair other_identity;
    check(net_identity_load_or_create((other_dir + "/identity.cfg").c_str(), &other_identity), "its identity");
    NetDeviceInfo other_info = device_info("ANA'S DECK", NetAppKind::piccolo, NET_CAPS_ALL,
                                           NET_CAP_SHARE | NET_CAP_SETTINGS);
    NetClient* other = new NetClient{};
    check(net_client_create(other, &other_identity, &other_info, (other_dir + "/devices.cfg").c_str()),
          "the other piccolo's client");
    check(hosts_show_code(hosts, beacon_name, now_seconds()) && hosts->code.offer.shown &&
              net_pair_code_valid(hosts->code.offer.shown_code) && pairing_code_notice_text(hosts) == HOSTS_NO_TEXT,
          "the phone shows a code");
    pump_for(&pump, 0.5);   // its listener registers with the beacon
    check(net_client_pair_beacon(other, &beacon_address, 1, hosts->code.offer.shown_code), "the piccolo types it");
    bool other_ready = false;
    end = now_seconds() + 10.0;
    while (now_seconds() < end && !(hosts->code.offer.done && hosts->code.offer.done_there_known))
    {
        pump_once(&pump);
        NetClientEvent event;
        while (net_client_poll(other, &event))
        {
            if (event.type == NetClientEventType::ready && event.newly_paired && event.device >= 0)
            {
                other_ready = true;
                net_client_set_grants(other, static_cast<uint32_t>(event.device), NET_CAP_STREAM);   // its DONE
            }
        }
    }
    check(other_ready, "paired on the piccolo's side");
    check(hosts->code.offer.done && std::strcmp(hosts->code.offer.done_info.name, "ANA'S DECK") == 0 &&
              hosts->code.offer.done_there == NET_CAP_STREAM && !hosts->code.offer.shown,
          "paired here, with what it granted: REMOTE PLAY; the code is gone");
    check(hosts->code.running && !hosts->code.beacon_on, "off the beacon; the listener stays (discoverable)");
    pump_for(&pump, 0.1);
    bool listed = false;
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        listed = listed || (hosts->known.list[i].name == "ANA'S DECK" && hosts->known.list[i].granted == NET_CAP_STREAM);
    }
    check(listed, "the piccolo is in the list, with REMOTE PLAY");
    int32_t typed_by = pairing_code_host_index(hosts);
    check(typed_by >= 0 && hosts->known.list[static_cast<size_t>(typed_by)].name == "ANA'S DECK",
          "DONE finds it in the list by its key");
    pairing_end_shown(hosts);
    check(!hosts->code.offer.done && !hosts->code.failed, "DONE: PAIR's code side starts over");
    net_client_destroy(other);
    delete other;
    net_keypair_wipe(&other_identity);
    hosts_destroy(hosts);
    delete hosts;

    // The files from before 2026-11-25: net_hosts.cfg (whom the phone went to)
    // joins net_devices.cfg, and hosts.cfg's access level counts until the
    // host says.
    std::string old_dir = root + "/phone_old";
    check(host_fs_make_directories(old_dir.c_str()), "an old phone's folder");
    char hex[2 * NET_KEY_SIZE + 1];
    host_bytes_to_hex(host_identity.public_key, NET_KEY_SIZE, hex, sizeof(hex));
    std::string old_hosts = std::string("[device:") + hex + "]\nname = OLD HOST\npaired = 2026-11-20\n";
    std::string old_info = std::string("[host:") + hex +
                           "]\naccess = stream\ninternet = true\naddress = 192.168.7.20\nport = 55420\nbeacon = old.beacon\n";
    check(host_fs_write_file((old_dir + "/net_hosts.cfg").c_str(), old_hosts.data(), old_hosts.size()) &&
              host_fs_write_file((old_dir + "/hosts.cfg").c_str(), old_info.data(), old_info.size()),
          "the old files");
    hosts = new Hosts{};
    pump.hosts = hosts;
    check(hosts_create(hosts, old_dir.c_str(), &internet_info), "hosts_create (old files)");
    check(hosts->known.list.size() == 1 && hosts->known.list[0].name == "OLD HOST" &&
              hosts->known.list[0].granted == (NET_CAP_GAMEPAD | NET_CAP_STREAM),
          "the old host, with what its level covered");
    check(host_fs_exists((old_dir + "/net_devices.cfg").c_str()) && !host_fs_exists((old_dir + "/net_hosts.cfg").c_str()),
          "net_hosts.cfg merged and set aside");
    // Before 2026-11-30 hosts.cfg kept the address, port and beacon: moved
    // once into net_devices.cfg (n17), the rest of hosts.cfg left.
    {
        NetAddress old_address;
        check(net_address_from_text("192.168.7.20", 55420, &old_address), "old address: parsed");
        check(hosts->known.list.size() == 1 && net_address_equal(hosts->known.list[0].address, old_address) &&
                  hosts->known.list[0].beacon == "old.beacon" && hosts->known.list[0].internet,
              "old address and beacon: still the host's");
        NetTrust moved;
        net_trust_file_lock();
        bool read = net_trust_load(&moved, (old_dir + "/net_devices.cfg").c_str());
        net_trust_file_unlock();
        check(read && moved.devices.size() == 1 && net_address_equal(moved.devices[0].address, old_address) &&
                  moved.devices[0].beacon == "old.beacon",
              "old address and beacon: in net_devices.cfg");
        SettingsFile old_file;
        settings_file_load(&old_file, (old_dir + "/hosts.cfg").c_str());
        std::string section = std::string("host:") + hex;
        check(settings_file_get(&old_file, section.c_str(), "address") == nullptr &&
                  settings_file_get(&old_file, section.c_str(), "port") == nullptr &&
                  settings_file_get(&old_file, section.c_str(), "beacon") == nullptr &&
                  settings_file_get(&old_file, section.c_str(), "internet") != nullptr,
              "old address and beacon: out of hosts.cfg, the rest kept");
    }
    hosts_destroy(hosts);
    delete hosts;
    pump.beacon_server = nullptr;
    pump.beacon_net = nullptr;

    // This phone's listener: discoverable, never listed on another
    // piccoletto, a piccolo's request to pair (bug 9).
    listener_checks(root);

    net_access_destroy(access);
    delete access;
    beacon_net_close(beacon_net);
    delete beacon_net;
    beacon_server_destroy(beacon_server);
    delete beacon_server;
    net_keypair_wipe(&host_identity);
    net_shutdown();

    if (g_failures == 0)
    {
        std::printf("hosts: all checks passed\n");
        return 0;
    }
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
}
