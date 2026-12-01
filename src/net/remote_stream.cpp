// REMOTE PLAY's side of the connection: asking for the stream, its tuning,
// its frames and counts, the host's game (running, headless, paused).

#include "remote_stream.h"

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
                      FramePixelFormat* format, uint32_t* frame, NetStreamInfo* info)
{
    return hosts->ok && net_client_service_take_frame(&hosts->net, pixels, width, height, format, frame, info);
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
    if (!hosts_streaming(hosts))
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
        SDL_Log("Network: %s", on ? "GO HEADLESS asked for" : "giving the game back to the host");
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
