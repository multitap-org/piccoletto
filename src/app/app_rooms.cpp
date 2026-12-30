// PUBLIC GAME ROOMS: the beacon's list while its screen is up, and joining a
// room of it (app_rooms.h).

#include "app_rooms.h"
#include "app.h"

#include <SDL3/SDL.h>

#include "app_ui_modes.h"
#include "net_beacon.h"
#include "net_host.h"

static const char* rooms_beacon(const App* app)
{
    return app->settings.beacon[0] != '\0' ? app->settings.beacon : NET_BEACON_DEFAULT_SERVER;   // BEACON SERVER
}

void rooms_enter(App* app)
{
    app->rooms.screen.scroll = 0.0f;
    if (!app->testing && app->hosts.ok)
    {
        public_rooms_start(&app->rooms.list, rooms_beacon(app), app->files.settings_folder.c_str());
    }
}

void rooms_leave(App* app)
{
    public_rooms_stop(&app->rooms.list);
}

// Once a frame, whatever the screen: a request that was left ends here.
void rooms_update(App* app)
{
    public_rooms_update(&app->rooms.list, net_seconds());
}

// The rows on screen; `places`: each one's place in the list.
static int32_t room_rows(App* app, RoomRow* rows, uint32_t* places)
{
    if (app->testing)
    {
        // --screen rooms: the screen with no beacon.
        static const RoomRow EXAMPLES[] = {{"LIVELY LYNX", "Tobu Tobu Girl", 1, 3, 0, 4, true, 24, false},
                                           {"QUIET OTTER", "Libbet and the Magic Floor", 0, 1, 2, 4, true, 87, false},
                                           {"BRAVE HERON", "Anguna", 1, 1, 2, 2, false, 0, true}};
        for (int32_t i = 0; i < 3; i++)
        {
            rows[i] = EXAMPLES[i];
        }
        return 3;
    }
    const NetPublicList* list = &app->rooms.list.list;
    int32_t count = 0;
    for (uint32_t i = 0; i < list->count; i++)
    {
        const BeaconRoomRecord* room = &list->rooms[i];
        if (!public_room_joinable(room))
        {
            continue;
        }
        RoomRow* row = &rows[count];
        row->name = room->name;
        row->game = room->info.title;
        row->players_in = room->info.players_in;
        row->player_seats = room->info.player_seats;
        row->spectators_in = room->info.spectators_in;
        row->spectator_seats = room->info.spectator_seats;
        row->has_ping = public_rooms_ping(&app->rooms.list, &room->meeting, &row->ping_ms);
        row->full = public_room_full(room);
        places[count] = i;
        count++;
    }
    return count;
}

// `*join`: the place in the list of the room whose JOIN ROOM was tapped, or -1.
NavRequest draw_rooms(App* app, int32_t* join)
{
    RoomRow rows[NET_PUBLIC_LIST_MAX];
    uint32_t places[NET_PUBLIC_LIST_MAX] = {};
    int32_t count = room_rows(app, rows, places);
    const NetPublicList* list = &app->rooms.list.list;
    // (With networking off there is nothing to wait for.)
    bool failed = !app->testing && (list->failed || !app->hosts.ok);
    RoomsScreenPress press = rooms_screen_draw(&app->rooms.screen, &app->ui, &app->strings, rows, count,
                                               list->loaded || app->testing, failed);
    if (press.refresh)
    {
        public_rooms_refresh(&app->rooms.list);
    }
    *join = press.join >= 0 && !app->testing ? static_cast<int32_t>(places[press.join]) : -1;
    return press.action;
}

void rooms_join(App* app, int32_t place)
{
    const NetPublicList* list = &app->rooms.list.list;
    if (place < 0 || static_cast<uint32_t>(place) >= list->count ||
        !hosts_set_guest_room(&app->hosts, app->settings.beacon, &list->rooms[place]))
    {
        return;
    }
    app->screens.home.selected = HOSTS_GUEST;
    go_to(app, Screen::remote_play);
    app->rooms.joined_here = true;
}
