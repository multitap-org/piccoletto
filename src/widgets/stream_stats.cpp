// Which side holds the stream back (stream_stats.h).

#include "stream_stats.h"

StreamLimit stream_stats_limit(const PadLink* link, double game_fps)
{
    if (!link->streaming || !link->host_known)
    {
        return StreamLimit::unknown;
    }
    double wanted = game_fps > 1.0 ? game_fps : 60.0;
    double game = link->host_game_fps_100 / 100.0;
    double sent = link->host_sent_fps_100 / 100.0;
    // The host: its game runs under 90% of its rate, or it sends fewer than
    // the game makes (its thread falls behind, or frames too big).
    if (game < wanted * 0.9 || sent < game * 0.9)
    {
        return StreamLimit::host;
    }
    // The network: what was sent doesn't arrive, or WebRTC holds a backlog.
    if (static_cast<double>(link->fps) < sent * 0.9 || link->lost > 0 || link->host_pending > 64u * 1024u)
    {
        return StreamLimit::network;
    }
    return StreamLimit::none;
}
