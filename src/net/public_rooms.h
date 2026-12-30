#pragma once

// The public rooms of a beacon, with no GUI:
//
// - PublicRooms: the list and the ping to each room while PUBLIC GAME ROOMS is
//   on screen (app_rooms.cpp). piccolo has its own of the same shape, for the
//   rooms it joins.
// - PublicRoomLookup: whether a guest link is a public room's, asked once when
//   the link is opened. The link itself doesn't say, and doesn't carry the
//   list's host check, which tells that the device that answers is the one
//   listed (net_client_join_public_named).
//
// multitap-net reads the list and measures (net_public_list.h, net_ping.h);
// the request is platform_fetch.h's and the pings have a thread of their own,
// since they need polling more often than once a frame.

#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL_atomic.h>
#include <SDL3/SDL_mutex.h>
#include <SDL3/SDL_thread.h>

#include "net_ping.h"
#include "net_public_list.h"
#include "platform_fetch.h"

struct PublicRooms
{
    bool          running = false;
    std::string   beacon;                  // whose list it is
    std::string   folder;                  // where an answer is written before it is read
    NetPublicList list;
    double        next_ask = 0.0;          // net_seconds()
    double        last_ask = -1.0;
    PlatformFetch fetch;
    std::vector<uint8_t> answer;           // (reused)

    // The pings. Between the two, `pings` is touched only with `ping_lock` held.
    NetPings*     pings = nullptr;
    SDL_Mutex*    ping_lock = nullptr;
    SDL_Thread*   ping_thread = nullptr;
    SDL_AtomicInt ping_stop = {};
};

// Starts with the list of `beacon` (its host name). `folder`: an existing one.
void public_rooms_start(PublicRooms* rooms, const char* beacon, const char* folder);
// Never waits. The list is kept a while, so it's there when a join is cancelled.
void public_rooms_stop(PublicRooms* rooms);
// Quitting: stopped, and the request waited for.
void public_rooms_shutdown(PublicRooms* rooms);
// Once a frame (`now`: net_seconds()), running or not.
void public_rooms_update(PublicRooms* rooms, double now);
// REFRESH: asks as soon as the beacon's pace allows (NET_PUBLIC_LIST_SECONDS).
void public_rooms_refresh(PublicRooms* rooms);
// A room's ping in milliseconds; false while it isn't known.
bool public_rooms_ping(PublicRooms* rooms, const BeaconId* meeting, uint32_t* ms);

// A room this device can join: its mode is STREAM (the others are for piccolo).
bool public_room_joinable(const BeaconRoomRecord* room);
// Every seat it has is taken.
bool public_room_full(const BeaconRoomRecord* room);

constexpr double PUBLIC_ROOM_LOOKUP_SECONDS = 4.0;   // no answer by then: joined as any guest link

enum class PublicRoomLookupResult
{
    none,       // nothing is being looked for
    looking,
    found,      // told once: `room` has it
    not_found,  // told once: a private link's room, or no list came
};

struct PublicRoomLookup
{
    bool          looking = false;
    std::string   token;
    double        deadline = 0.0;
    PlatformFetch fetch;
    std::vector<uint8_t> answer;           // (reused)
};

void public_room_lookup_start(PublicRoomLookup* lookup, const char* beacon, const char* token, const char* folder, double now);
void public_room_lookup_stop(PublicRoomLookup* lookup);
void public_room_lookup_shutdown(PublicRoomLookup* lookup);
PublicRoomLookupResult public_room_lookup_update(PublicRoomLookup* lookup, double now, BeaconRoomRecord* room);
// The STREAM room of `token` in a list's bytes; false if it isn't there.
bool public_room_find(const uint8_t* data, size_t size, const char* token, BeaconRoomRecord* room);
