// The whole way of a public STREAM room, against the real `beacon` binary: a
// host opens one, the beacon lists it, the list comes here over HTTP with its
// ping, a guest link is found in it, and this device joins over WebRTC once
// the host accepts.
//
// Usage: piccoletto_public_join_test <beacon binary> <scratch folder>

#include <cstdio>
#include <cstring>
#include <string>

#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <SDL3/SDL.h>

#include "host_fs.h"
#include "hosts.h"
#include "net_access.h"
#include "net_http.h"
#include "public_rooms.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        g_failures++;
    }
}

struct World
{
    NetAccess*  host = nullptr;
    Hosts*      hosts = nullptr;
    PublicRooms rooms;
    bool        accept = true;
    uint32_t    asked = 0;
};

static void pump(World* world)
{
    NetAccessEvent event;
    while (net_access_poll(world->host, &event))
    {
        if (event.type == NetAccessEventType::guest_asking)
        {
            world->asked++;
            check(event.guest_public, "asked about a guest of the public room");
            net_access_guest_answer(world->host, event.peer, event.key, world->accept);
        }
    }
    hosts_update(world->hosts, net_seconds());
    public_rooms_update(&world->rooms, net_seconds());
    SDL_Delay(2);
}

static void wait_for_list(World* world, double seconds)
{
    double end = net_seconds() + seconds;
    while (net_seconds() < end && world->rooms.list.count == 0)
    {
        pump(world);
    }
}

static void wait_for_link(World* world, double seconds)
{
    double end = net_seconds() + seconds;
    while (net_seconds() < end && world->hosts->link.status == LinkStatus::connecting)
    {
        pump(world);
    }
}

static void check_lookup(World* world, const char* url, const char* token, const char* folder, PublicRoomLookupResult want,
                         const char* what)
{
    PublicRoomLookup lookup;
    BeaconRoomRecord room;
    public_room_lookup_start(&lookup, url, token, folder, net_seconds());
    PublicRoomLookupResult result = PublicRoomLookupResult::looking;
    double end = net_seconds() + 2.0 * PUBLIC_ROOM_LOOKUP_SECONDS;
    while (net_seconds() < end && result == PublicRoomLookupResult::looking)
    {
        pump(world);
        result = public_room_lookup_update(&lookup, net_seconds(), &room);
    }
    check(result == want, what);
    check(want != PublicRoomLookupResult::found || std::strcmp(room.token, token) == 0, "the link's room is the one found");
    public_room_lookup_shutdown(&lookup);
}

static void run(World* world, const std::string& dir, const char* url)
{
    NetKeypair key;
    net_keypair_generate(&key);
    NetDeviceInfo host_info;
    net_device_info_set_name(&host_info, "LIVING ROOM");
    host_info.kind = NetAppKind::piccolo;
    host_info.offers = NET_CAPS_ALL;
    check(net_access_create(world->host, 0, &host_info, &key, (dir + "/host_devices.cfg").c_str()) &&
              net_access_set_signal(world->host, url, nullptr),
          "the host");
    NetDeviceInfo info;
    net_device_info_set_name(&info, "VISITOR");
    info.kind = NetAppKind::piccoletto;
    info.uses = NET_CAP_GAMEPAD | NET_CAP_STREAM;
    check(hosts_create(world->hosts, dir.c_str(), &info), "this device");

    uint8_t owner[NET_GUEST_OWNER_KEY_SIZE];
    NetGuestLink link;
    BeaconRoomInfo room_info;
    std::snprintf(room_info.title, sizeof(room_info.title), "%s", "Lotus Racer");
    std::snprintf(room_info.core_name, sizeof(room_info.core_name), "%s", "lotus");
    check(net_guest_public_link_make(owner, &link) && net_access_public_open(world->host, owner, &room_info, 1, 1), "the room opens");
    double end = net_seconds() + 10.0;
    NetAccessPublicState state;
    net_access_public_state(world->host, &state);
    while (net_seconds() < end && state.status != NetSignalPublicStatus::listed)
    {
        pump(world);
        net_access_public_state(world->host, &state);
    }

    // The list and the ping.
    public_rooms_start(&world->rooms, url, dir.c_str());
    wait_for_list(world, 10.0);
    check(world->rooms.list.count == 1 && public_room_joinable(&world->rooms.list.rooms[0]) &&
              std::strcmp(world->rooms.list.rooms[0].name, state.name) == 0,
          "the room is listed here");
    if (world->rooms.list.count != 1)
    {
        return;
    }
    BeaconRoomRecord room = world->rooms.list.rooms[0];
    uint32_t ping = 0;
    end = net_seconds() + 10.0;
    while (net_seconds() < end && !public_rooms_ping(&world->rooms, &room.meeting, &ping))
    {
        pump(world);
    }
    check(ping > 0, "its ping");
    public_rooms_stop(&world->rooms);

    check_lookup(world, url, link.token, dir.c_str(), PublicRoomLookupResult::found, "a public room's link is found");
    check_lookup(world, url, "abcdefghijklmnopqrstuvwxyz", dir.c_str(), PublicRoomLookupResult::not_found, "a private link isn't");

    // Joining.
    check(hosts_set_guest_room(world->hosts, url, &room) && hosts_connect(world->hosts, HOSTS_GUEST), "joins");
    wait_for_link(world, 20.0);
    check(world->hosts->link.status == LinkStatus::ready && world->asked == 1, "in, once the host was asked");
    hosts_clear_guest(world->hosts);
    end = net_seconds() + 1.0;
    while (net_seconds() < end)
    {
        pump(world);
    }
    room.info.host_check[0] ^= 1;
    check(hosts_set_guest_room(world->hosts, url, &room) && hosts_connect(world->hosts, HOSTS_GUEST), "joins another host's");
    wait_for_link(world, 20.0);
    check(world->hosts->link.status == LinkStatus::failed && world->hosts->link.refusal == NetClientRefusal::guest_other_host &&
              world->asked == 1,
          "a device that isn't the listed one isn't joined, and isn't asked");
    hosts_clear_guest(world->hosts);
}

int main(int argc, char** argv)
{
    if (argc < 3)
    {
        std::printf("FAIL: usage: piccoletto_public_join_test <beacon binary> <scratch folder>\n");
        return 1;
    }
    std::string dir = argv[2];
    host_fs_make_directories(argv[2]);
    // On ports of its own for this run.
    int port = 50100 + (getpid() % 3000) * 2;
    std::string port_text = std::to_string(port);
    std::string signal_text = std::to_string(port + 1);
    std::string url = "ws://127.0.0.1:" + signal_text + "/signal";
    const char* beacon_argv[] = {argv[1], "--bind", "127.0.0.1", "--port", port_text.c_str(), "--secondary-port", "0",
                                 "--signal-port", signal_text.c_str(), "--stats-interval", "0", "--log-level", "warning", nullptr};
    pid_t beacon = 0;
    if (posix_spawn(&beacon, argv[1], nullptr, nullptr, const_cast<char**>(beacon_argv), environ) != 0)
    {
        std::printf("FAIL: could not start %s\n", argv[1]);
        return 1;
    }
    SDL_Delay(500);   // (it listens; the host tries again if it was slower)
    net_init();
    check(net_http_init("piccoletto/test"), "HTTP");
    World world;
    world.host = new NetAccess{};
    world.hosts = new Hosts{};
    run(&world, dir, url.c_str());
    public_rooms_shutdown(&world.rooms);
    hosts_destroy(world.hosts);
    delete world.hosts;
    net_access_destroy(world.host);
    delete world.host;
    net_http_shutdown();
    net_shutdown();
    kill(beacon, SIGTERM);
    waitpid(beacon, nullptr, 0);
    if (g_failures == 0)
    {
        std::printf("public_join: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
