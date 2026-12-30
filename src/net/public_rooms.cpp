// The public rooms of a beacon: the list with its pings, and whether a guest
// link is one of them (public_rooms.h).

#include "public_rooms.h"

#include <cstring>

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_timer.h>

#include "net_host.h"
#include "net_signal.h"

constexpr uint32_t PING_POLL_MS = 1;
// Off the screen for less than this, the list is still worth showing until the next one comes.
constexpr double   LIST_KEPT_SECONDS = 30.0;

// --- The rooms --------------------------------------------------------------

bool public_room_joinable(const BeaconRoomRecord* room)
{
    return room->info.mode == BeaconRoomMode::STREAM;
}

bool public_room_full(const BeaconRoomRecord* room)
{
    return room->info.players_in >= room->info.player_seats && room->info.spectators_in >= room->info.spectator_seats;
}

// --- The pings --------------------------------------------------------------

static int ping_poll_thread(void* user)
{
    PublicRooms* rooms = static_cast<PublicRooms*>(user);
    while (SDL_GetAtomicInt(&rooms->ping_stop) == 0)
    {
        SDL_LockMutex(rooms->ping_lock);
        net_pings_poll(rooms->pings, net_seconds());
        SDL_UnlockMutex(rooms->ping_lock);
        SDL_Delay(PING_POLL_MS);
    }
    return 0;
}

static void stop_pings(PublicRooms* rooms)
{
    if (rooms->ping_thread != nullptr)
    {
        SDL_SetAtomicInt(&rooms->ping_stop, 1);
        SDL_WaitThread(rooms->ping_thread, nullptr);
        rooms->ping_thread = nullptr;
    }
    if (rooms->pings != nullptr)
    {
        net_pings_destroy(rooms->pings);
        rooms->pings = nullptr;
    }
    if (rooms->ping_lock != nullptr)
    {
        SDL_DestroyMutex(rooms->ping_lock);
        rooms->ping_lock = nullptr;
    }
}

// Without them (no WebRTC in this build, no thread) the rooms are listed with no ping.
static void start_pings(PublicRooms* rooms)
{
    rooms->pings = net_pings_create(net_signal_url(rooms->beacon.c_str()).c_str(), net_signal_stun(rooms->beacon.c_str()).c_str());
    if (rooms->pings == nullptr)
    {
        return;
    }
    rooms->ping_lock = SDL_CreateMutex();
    if (rooms->ping_lock == nullptr)
    {
        stop_pings(rooms);
        return;
    }
    SDL_SetAtomicInt(&rooms->ping_stop, 0);
    rooms->ping_thread = SDL_CreateThread(ping_poll_thread, "room pings", rooms);
    if (rooms->ping_thread == nullptr)
    {
        stop_pings(rooms);
    }
}

// Only the rooms that are shown: a ping costs its host a connection.
static void measure(PublicRooms* rooms)
{
    if (rooms->pings == nullptr)
    {
        return;
    }
    BeaconId meetings[NET_PUBLIC_LIST_MAX];
    uint32_t count = 0;
    for (uint32_t i = 0; i < rooms->list.count; i++)
    {
        if (public_room_joinable(&rooms->list.rooms[i]))
        {
            meetings[count] = rooms->list.rooms[i].meeting;
            count++;
        }
    }
    SDL_LockMutex(rooms->ping_lock);
    net_pings_set_rooms(rooms->pings, meetings, count);
    SDL_UnlockMutex(rooms->ping_lock);
}

bool public_rooms_ping(PublicRooms* rooms, const BeaconId* meeting, uint32_t* ms)
{
    if (rooms->pings == nullptr)
    {
        return false;
    }
    SDL_LockMutex(rooms->ping_lock);
    NetPingResult result = net_pings_result(rooms->pings, meeting, ms);
    SDL_UnlockMutex(rooms->ping_lock);
    return result == NetPingResult::measured;
}

// --- The list ---------------------------------------------------------------

void public_rooms_start(PublicRooms* rooms, const char* beacon, const char* folder)
{
    if (rooms->running)
    {
        return;
    }
    if (rooms->beacon != beacon)
    {
        platform_fetch_drop(&rooms->fetch);   // (another beacon's answer isn't this list)
        rooms->list = NetPublicList{};
    }
    else if (net_seconds() - rooms->last_ask > LIST_KEPT_SECONDS)
    {
        rooms->list = NetPublicList{};
    }
    rooms->beacon = beacon;
    rooms->folder = folder;
    public_rooms_refresh(rooms);   // (closed and opened again soon after: the beacon's pace holds all the same)
    rooms->running = true;
    start_pings(rooms);
    measure(rooms);   // (the list kept from before)
}

void public_rooms_stop(PublicRooms* rooms)
{
    if (rooms->running)
    {
        stop_pings(rooms);
        rooms->running = false;
    }
}

void public_rooms_shutdown(PublicRooms* rooms)
{
    public_rooms_stop(rooms);
    platform_fetch_shutdown(&rooms->fetch);
}

void public_rooms_refresh(PublicRooms* rooms)
{
    rooms->next_ask = rooms->last_ask < 0.0 ? 0.0 : rooms->last_ask + NET_PUBLIC_LIST_SECONDS;
}

void public_rooms_update(PublicRooms* rooms, double now)
{
    PlatformFetchState state = platform_fetch_update(&rooms->fetch, &rooms->answer);
    if (state == PlatformFetchState::done || state == PlatformFetchState::failed)
    {
        bool came = state == PlatformFetchState::done && !rooms->answer.empty();
        if (net_public_list_refresh(&rooms->list, came ? rooms->answer.data() : nullptr, rooms->answer.size()))
        {
            measure(rooms);
        }
    }
    if (!rooms->running || rooms->fetch.running || now < rooms->next_ask)
    {
        return;
    }
    rooms->last_ask = now;
    rooms->next_ask = now + NET_PUBLIC_LIST_SECONDS;
    std::string url = net_public_list_url(rooms->beacon.c_str());
    std::string path = rooms->folder + "/public_rooms.bin";
    if (!platform_fetch_start(&rooms->fetch, url.c_str(), path.c_str(), NET_PUBLIC_LIST_MAX_BYTES))
    {
        net_public_list_refresh(&rooms->list, nullptr, 0);   // (it says it failed)
    }
}

// --- A guest link's room ----------------------------------------------------

bool public_room_find(const uint8_t* data, size_t size, const char* token, BeaconRoomRecord* room)
{
    NetPublicList* list = new NetPublicList{};   // (some 40 KB: not on the stack)
    bool found = false;
    if (net_public_list_refresh(list, data, size))
    {
        for (uint32_t i = 0; i < list->count && !found; i++)
        {
            const BeaconRoomRecord* one = &list->rooms[i];
            if (public_room_joinable(one) && std::strcmp(one->token, token) == 0)
            {
                *room = *one;
                found = true;
            }
        }
    }
    delete list;
    return found;
}

void public_room_lookup_start(PublicRoomLookup* lookup, const char* beacon, const char* token, const char* folder, double now)
{
    public_room_lookup_stop(lookup);
    std::string url = net_public_list_url(beacon);
    std::string path = std::string(folder) + "/guest_room.bin";
    // (False too while the last link's request is still ending: this one is
    // joined as a private link would be.)
    if (!platform_fetch_start(&lookup->fetch, url.c_str(), path.c_str(), NET_PUBLIC_LIST_MAX_BYTES))
    {
        return;
    }
    lookup->looking = true;
    lookup->token = token;
    lookup->deadline = now + PUBLIC_ROOM_LOOKUP_SECONDS;
}

void public_room_lookup_stop(PublicRoomLookup* lookup)
{
    platform_fetch_drop(&lookup->fetch);
    lookup->looking = false;
    lookup->token.clear();
}

void public_room_lookup_shutdown(PublicRoomLookup* lookup)
{
    public_room_lookup_stop(lookup);
    platform_fetch_shutdown(&lookup->fetch);
}

PublicRoomLookupResult public_room_lookup_update(PublicRoomLookup* lookup, double now, BeaconRoomRecord* room)
{
    PlatformFetchState state = platform_fetch_update(&lookup->fetch, &lookup->answer);
    if (!lookup->looking)
    {
        return PublicRoomLookupResult::none;
    }
    if (state == PlatformFetchState::running && now < lookup->deadline)
    {
        return PublicRoomLookupResult::looking;
    }
    bool found = state == PlatformFetchState::done && !lookup->answer.empty() &&
                 public_room_find(lookup->answer.data(), lookup->answer.size(), lookup->token.c_str(), room);
    public_room_lookup_stop(lookup);
    return found ? PublicRoomLookupResult::found : PublicRoomLookupResult::not_found;
}
