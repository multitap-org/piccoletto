// Checks public_rooms.h: which rooms of a beacon's list a piccoletto can join,
// which are full, and a guest link found in the list by its token. No network.

#include <cstdio>
#include <cstring>
#include <vector>

#include "net_guest.h"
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

static BeaconRoomRecord make_room(BeaconRoomMode mode, const char* name)
{
    BeaconRoomRecord room;
    uint8_t owner[NET_GUEST_OWNER_KEY_SIZE];
    NetGuestLink link;
    check(net_guest_public_link_make(owner, &link), "a link");
    std::snprintf(room.room, sizeof(room.room), "%s", link.room);
    std::snprintf(room.token, sizeof(room.token), "%s", link.token);
    std::snprintf(room.name, sizeof(room.name), "%s", name);
    room.meeting = link.meeting;
    room.info.mode = mode;
    room.info.player_seats = 2;
    room.info.spectator_seats = 1;
    room.info.host_check[0] = 7;
    std::snprintf(room.info.title, sizeof(room.info.title), "%s", "Lotus Racer");
    std::snprintf(room.info.core_name, sizeof(room.info.core_name), "%s", "lotus");
    std::snprintf(room.info.game_id, sizeof(room.info.game_id), "%s", "crc32:89abcdef-1048576");
    return room;
}

int main()
{
    BeaconRoomRecord rooms[2] = {make_room(BeaconRoomMode::STREAM, "Lively Lynx"), make_room(BeaconRoomMode::ROLLBACK, "Quiet Otter")};
    check(public_room_joinable(&rooms[0]) && !public_room_joinable(&rooms[1]), "only STREAM rooms are for piccoletto");

    BeaconRoomRecord seats = rooms[0];
    check(!public_room_full(&seats), "free seats");
    seats.info.players_in = 2;
    check(!public_room_full(&seats), "a seat to watch from");
    seats.info.spectators_in = 1;
    check(public_room_full(&seats), "every seat taken");
    seats.info.spectators_in = 0;
    seats.info.spectator_seats = 0;
    check(public_room_full(&seats), "no spectators, and the players are in");

    std::vector<uint8_t> data(BEACON_ROOM_LIST_HEAD_SIZE + 2 * BEACON_ROOM_RECORD_SIZE);
    check(beacon_room_list_encode_head(2, data.data()), "the list's head");
    for (uint32_t i = 0; i < 2; i++)
    {
        check(beacon_room_list_encode_record(&rooms[i], data.data() + BEACON_ROOM_LIST_HEAD_SIZE + i * BEACON_ROOM_RECORD_SIZE),
              "a record");
    }
    BeaconRoomRecord found;
    check(public_room_find(data.data(), data.size(), rooms[0].token, &found) && std::strcmp(found.name, "Lively Lynx") == 0 &&
              found.info.host_check[0] == 7,
          "a link's room is found by its token");
    check(!public_room_find(data.data(), data.size(), rooms[1].token, &found), "a room of another mode isn't");
    check(!public_room_find(data.data(), data.size(), "abcdefghijklmnopqrstuvwxyz", &found), "a private link isn't there");
    check(!public_room_find(data.data(), 20, rooms[0].token, &found), "a list cut short");
    check(!public_room_find(nullptr, 0, rooms[0].token, &found), "no list");

    if (g_failures == 0)
    {
        std::printf("public_rooms: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
