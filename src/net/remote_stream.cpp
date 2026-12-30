// REMOTE PLAY's side of the connection: asking for the stream, its tuning,
// its frames and counts, the host's game (running, headless, paused).

#include "remote_stream.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL_timer.h>

// --- Tuning -----------------------------------------------------------------

// stream_tuning to the host, while streaming (under the lock).
void remote_stream_send_tuning(Hosts* hosts)
{
    if (!hosts->stream.tuning_wanted || hosts->stream.flags == 0 || hosts->link.status != LinkStatus::ready)
    {
        return;
    }
    uint8_t message[8];
    size_t size = net_stream_write_tuning(message, sizeof(message), NET_STREAM_TUNING, &hosts->stream.tuning);
    if (size > 0)
    {
        net_client_send(&hosts->net.client, NetChannel::control, message, size);
    }
}

// Under the client's lock, once the stream is asked for.
void remote_stream_send_user_name(Hosts* hosts)
{
    if (hosts->stream.flags == 0 || hosts->link.status != LinkStatus::ready)
    {
        return;
    }
    uint8_t message[NET_USER_NAME_SIZE + 8];
    size_t size = net_stream_write_user_name(message, sizeof(message), hosts->stream.user_name);
    if (size > 0)
    {
        net_client_send(&hosts->net.client, NetChannel::control, message, size);
    }
}

void hosts_set_user_name(Hosts* hosts, const char* user_name)
{
    if (std::strcmp(hosts->stream.user_name, user_name) == 0)
    {
        return;
    }
    std::snprintf(hosts->stream.user_name, sizeof(hosts->stream.user_name), "%s", user_name);
    if (hosts->ok)
    {
        net_client_service_lock(&hosts->net);
        remote_stream_send_user_name(hosts);
        net_client_service_unlock(&hosts->net);
    }
}

void hosts_set_stream_tuning(Hosts* hosts, const NetStreamTuning* tuning)
{
    bool same = hosts->stream.tuning_wanted && hosts->stream.tuning.delay == tuning->delay &&
                hosts->stream.tuning.delay_ms == tuning->delay_ms && hosts->stream.tuning.run_ahead == tuning->run_ahead;
    if (same || !hosts->ok)
    {
        return;
    }
    hosts->stream.tuning = *tuning;
    hosts->stream.tuning_wanted = true;
    net_client_service_lock(&hosts->net);
    remote_stream_send_tuning(hosts);
    net_client_service_unlock(&hosts->net);
}

bool hosts_stream_tuning_result(const Hosts* hosts, NetStreamTuning* tuning)
{
    if (!hosts->stream.has_tuning_result || hosts->stream.flags == 0 || hosts->link.status != LinkStatus::ready)
    {
        return false;
    }
    *tuning = hosts->stream.tuning_result;
    return true;
}

// --- The stream -------------------------------------------------------------

void hosts_stream_start(Hosts* hosts)
{
    hosts->stream.flags = NET_STREAM_WANT_VIDEO | NET_STREAM_WANT_AUDIO;
    if (hosts->ok && hosts->link.status == LinkStatus::ready)
    {
        net_client_service_lock(&hosts->net);
        bool asked = net_client_service_set_stream(&hosts->net, hosts->stream.flags);
        hosts->stream.has_tuning_result = false;
        remote_stream_send_tuning(hosts);
        remote_stream_send_user_name(hosts);
        net_client_service_unlock(&hosts->net);
        SDL_Log("Network: remote play %s", asked ? "asked for" : "NOT asked for (not ready)");
    }
}

void hosts_stream_stop(Hosts* hosts)
{
    if (hosts->stream.flags == 0)
    {
        return;
    }
    hosts->stream.flags = 0;
    hosts->stream.has_tuning_result = false;
    hosts->stream.headless_yours = false;   // (the host comes back by itself when the stream stops)
    hosts->stream.headless_on = false;
    if (hosts->ok)
    {
        net_client_service_lock(&hosts->net);
        net_client_service_set_stream(&hosts->net, 0);
        net_client_service_unlock(&hosts->net);
    }
}

bool hosts_take_frame(Hosts* hosts, std::vector<uint8_t>* pixels, uint32_t* width, uint32_t* height,
                      FramePixelFormat* format, uint32_t* frame, NetStreamInfo* info, uint32_t* input)
{
    return hosts->ok && net_client_service_take_frame(&hosts->net, pixels, width, height, format, frame, info, input);
}

bool hosts_streaming(const Hosts* hosts)
{
    return hosts->ok && hosts->link.status == LinkStatus::ready && hosts->stream.flags != 0;
}

void hosts_set_frame_queue(Hosts* hosts, uint32_t depth)
{
    if (hosts->ok)
    {
        net_client_service_set_frame_queue(&hosts->net, depth);
    }
}

void hosts_stream_stats(Hosts* hosts, NetClientStreamStats* stats)
{
    *stats = NetClientStreamStats{};
    if (hosts->ok)
    {
        net_client_service_lock(&hosts->net);
        net_client_service_stream_stats(&hosts->net, stats);
        net_client_service_unlock(&hosts->net);
    }
}

// --- The host's game --------------------------------------------------------

void hosts_go_headless(Hosts* hosts, bool on)
{
    if (!hosts_streaming(hosts) || !hosts_headless_offered(hosts))
    {
        return;
    }
    uint8_t message[4];
    size_t size = net_stream_write_go_headless(message, sizeof(message), on);
    if (size > 0)
    {
        net_client_service_lock(&hosts->net);
        net_client_send(&hosts->net.client, NetChannel::control, message, size);
        net_client_service_unlock(&hosts->net);
        SDL_Log("Network: %s", on ? "HEADLESS MODE asked for" : "giving the game back to the host");
    }
}

// HEADLESS MODE is the owner's only (Andrés, 2026-12-16, Q12): a paired
// host, never a guest link's.
bool hosts_headless_offered(const Hosts* hosts)
{
    return hosts->link.linked != HOSTS_GUEST;
}

// ▶ GBA N, the owner's too (Andrés, 2026-12-16): a guest link never shows
// it, whatever the host sent (it drops a guest's console start anyway).
const char* hosts_console_offered(const Hosts* hosts)
{
    if (!hosts_streaming(hosts) || hosts->link.linked == HOSTS_GUEST || hosts->stream.console_offer.number == 0)
    {
        return "";
    }
    return hosts->stream.console_offer.short_name.c_str();
}

void hosts_start_console(Hosts* hosts)
{
    if (hosts_console_offered(hosts)[0] == '\0')
    {
        return;
    }
    uint8_t message[4];
    size_t size = net_stream_write_console_start(message, sizeof(message), hosts->stream.console_offer.number);
    if (size > 0)
    {
        net_client_service_lock(&hosts->net);
        net_client_send(&hosts->net.client, NetChannel::control, message, size);
        net_client_service_unlock(&hosts->net);
        SDL_Log("Network: starting console %u on our port", hosts->stream.console_offer.number);
    }
}

int32_t hosts_game_running(const Hosts* hosts)
{
    if (hosts->link.status != LinkStatus::ready || !hosts->stream.game_known)
    {
        return -1;
    }
    return hosts->stream.game.running ? 1 : 0;
}

bool hosts_pause(const Hosts* hosts, uint32_t* causes)
{
    if (hosts->link.status != LinkStatus::ready || !hosts->stream.pause_offered)
    {
        *causes = 0;
        return false;
    }
    *causes = hosts->stream.pause_causes;
    return true;
}

void hosts_toggle_pause(Hosts* hosts)
{
    if (!hosts->ok || hosts->link.status != LinkStatus::ready || !hosts->stream.pause_offered)
    {
        return;
    }
    // A toggle acts on the press; the release keeps press / release paired
    // like every other action.
    uint8_t press[64];
    uint8_t release[64];
    size_t press_size = net_settings_write_action(press, sizeof(press), "pause", true);
    size_t release_size = net_settings_write_action(release, sizeof(release), "pause", false);
    if (press_size == 0 || release_size == 0)
    {
        return;
    }
    net_client_service_lock(&hosts->net);
    net_client_send(&hosts->net.client, NetChannel::control, press, press_size);
    net_client_send(&hosts->net.client, NetChannel::control, release, release_size);
    net_client_service_unlock(&hosts->net);
    SDL_Log("Network: PAUSE sent (%s)", (hosts->stream.pause_causes & NET_PAUSE_USER) != 0 ? "resume" : "pause");
}

// --- The host's messages, and the connection coming and going ---------------

// Its stream tuning, headless state, actions (PAUSE) and game state: true
// when the message was one of them.
bool remote_stream_message(Hosts* hosts, const NetClientEvent* event)
{
    // What the host applies of our stream_tuning (again whenever it changes).
    if (event->size > 0 && event->data[0] == NET_STREAM_TUNING_RESULT)
    {
        NetStreamTuning result;
        if (net_stream_read_tuning(event->data, event->size, NET_STREAM_TUNING_RESULT, &result))
        {
            if (!hosts->stream.has_tuning_result || result.delay_ms != hosts->stream.tuning_result.delay_ms ||
                result.delay != hosts->stream.tuning_result.delay)
            {
                SDL_Log("Network: the host runs the stream with a %u ms frame delay (mode %d), run-ahead %u",
                        static_cast<unsigned>(result.delay_ms), static_cast<int>(result.delay),
                        static_cast<unsigned>(result.run_ahead));
            }
            hosts->stream.tuning_result = result;
            hosts->stream.has_tuning_result = true;
        }
        return true;
    }
    // HEADLESS MODE: the host's state (the answer to ours, or a change on its side).
    if (event->size > 0 && event->data[0] == NET_STREAM_HEADLESS_STATE)
    {
        bool on = false;
        bool yours = false;
        if (net_stream_read_headless_state(event->data, event->size, &on, &yours))
        {
            if (on != hosts->stream.headless_on || yours != hosts->stream.headless_yours)
            {
                SDL_Log("Network: the host %s", on ? (yours ? "is headless: this phone has the game" : "is headless for another device")
                                                   : "shows its window again");
            }
            hosts->stream.headless_on = on;
            hosts->stream.headless_yours = yours;
        }
        return true;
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
            if (offered && causes != hosts->stream.pause_causes)
            {
                SDL_Log("Network: the host's game %s (causes 0x%x)", causes != 0 ? "is paused" : "runs", causes);
            }
            hosts->stream.pause_offered = offered;
            hosts->stream.pause_causes = offered ? causes : 0;
        }
        return true;
    }
    // What the host did with the stream's frames the last second (STATS).
    if (event->size > 0 && event->data[0] == NET_STREAM_STATS)
    {
        NetStreamHostStats stats;
        if (net_stream_read_stats(event->data, event->size, &stats))
        {
            hosts->stream.host_stats = stats;
            hosts->stream.host_stats_at = static_cast<double>(SDL_GetTicks()) / 1000.0;
        }
        return true;
    }
    // The console we stream (sent when we start watching one, and on each
    // change: a PORT MANAGER move, a console starting on our port).
    if (event->size > 0 && event->data[0] == NET_STREAM_CONSOLE)
    {
        NetStreamConsole console;
        if (net_stream_read_console(event->data, event->size, &console))
        {
            bool changed = hosts->stream.console_known && console.number != hosts->stream.console.number;
            if (changed)
            {
                hosts->stream.console_changes++;
            }
            SDL_Log("Network: streaming console %u%s%s", console.number, console.short_name.empty() ? "" : ": ",
                    console.short_name.c_str());
            hosts->stream.console = console;
            hosts->stream.console_known = true;
        }
        return true;
    }
    // ▶ GBA N: the console we may start on our port (0 = none).
    if (event->size > 0 && event->data[0] == NET_STREAM_CONSOLE_OFFER)
    {
        NetStreamConsole offer;
        if (net_stream_read_console_offer(event->data, event->size, &offer))
        {
            SDL_Log("Network: %s", offer.number != 0 ? "the host offers our port's console" : "no console offered");
            hosts->stream.console_offer = offer;
        }
        return true;
    }
    // Whether a game runs (sent when connected and when it changes).
    if (event->size > 0 && event->data[0] == NET_GAME_STATE_MESSAGE)
    {
        if (net_content_read_game_state(event->data, event->size, &hosts->stream.game))
        {
            hosts->stream.game_known = true;
            if (hosts->link.linked == HOSTS_GUEST && !hosts->stream.game.game.empty())
            {
                // A guest knows its host by the game (no name was paired).
                char title[NET_GUEST_MAX_TITLE + 1];
                net_guest_title_clean(hosts->stream.game.game.c_str(), title);
                hosts->guest.host.name = title;
            }
            SDL_Log("Network: the host %s", hosts->stream.game.running ? "runs a game" : "runs no game");
        }
        return true;
    }
    return false;
}

// A connection is ready (hosts_forget_state emptied what the last one said):
// the stream wanted (REMOTE PLAY is open) is asked for.
void remote_stream_link_ready(Hosts* hosts)
{
    if (hosts->stream.flags != 0)
    {
        bool asked = net_client_service_set_stream(&hosts->net, hosts->stream.flags);
        SDL_Log("Network: remote play %s", asked ? "asked for" : "NOT asked for (not ready)");
        hosts->stream.has_tuning_result = false;
        remote_stream_send_tuning(hosts);
        remote_stream_send_user_name(hosts);
    }
}
