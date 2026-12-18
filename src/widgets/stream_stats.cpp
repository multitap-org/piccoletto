// REMOTE PLAY's STATS: both sides' last second (stream_stats.h).

#include "stream_stats.h"

#include <cmath>
#include <cstdio>

#include "piccoletto_text.h"
#include "retro_ui.h"

static constexpr float MARGIN = 4.0f;    // from the screen's edge
static constexpr float PAD = 4.0f;       // inside the panel
static constexpr float LINE_GAP = 2.0f;
static constexpr float BACKDROP = 0.72f; // the panel's see-through black
static constexpr uint32_t BLACK = 0xFF000000u;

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

// "33.1" from hundredths.
static void hundredths(uint32_t value, char* out, size_t capacity)
{
    std::snprintf(out, capacity, "%.1f", value / 100.0);
}

void stream_stats_draw(const TouchUi* ui, const Localization* strings, const PadLink* link, double game_fps, float top)
{
    const RetroUiPalette* palette = &ui->palette;
    char here[160];
    char decode[16];
    std::snprintf(decode, sizeof(decode), "%.2f", link->decode_us / 1000.0);
    std::snprintf(here, sizeof(here), piccoletto_text(strings, Str::stats_here), static_cast<unsigned>(link->fps), decode,
                  static_cast<unsigned>(link->ping_ms), static_cast<unsigned>(link->lost),
                  static_cast<unsigned>(link->not_shown));
    char host[160];
    if (link->host_known)
    {
        char game[16];
        char sent[16];
        char code[16];
        hundredths(link->host_game_fps_100, game, sizeof(game));
        hundredths(link->host_sent_fps_100, sent, sizeof(sent));
        std::snprintf(code, sizeof(code), "%.2f", link->host_code_us / 1000.0);
        std::snprintf(host, sizeof(host), piccoletto_text(strings, Str::stats_host), game, sent, code,
                      static_cast<unsigned>(link->host_skipped));
    }
    else
    {
        std::snprintf(host, sizeof(host), "%s", piccoletto_text(strings, Str::stats_host_unknown));
    }
    Str verdict = Str::stats_limit_unknown;
    uint32_t verdict_argb = palette->text_disabled;
    switch (stream_stats_limit(link, game_fps))
    {
        case StreamLimit::unknown: break;
        case StreamLimit::none:    verdict = Str::stats_limit_none; verdict_argb = palette->check; break;
        case StreamLimit::host:    verdict = Str::stats_limit_host; verdict_argb = palette->highlight; break;
        case StreamLimit::network: verdict = Str::stats_limit_network; verdict_argb = palette->highlight; break;
    }
    const char* lines[4] = {piccoletto_text(strings, Str::stats_title), here, host, piccoletto_text(strings, verdict)};
    uint32_t colors[4] = {palette->section, palette->text, palette->text, verdict_argb};
    float line_height = touch_ui_text_height(ui, TouchText::normal);
    float widest = 0.0f;
    for (const char* line : lines)
    {
        float width = touch_ui_text_width(ui, line, TouchText::normal);
        widest = width > widest ? width : widest;
    }
    float room = touch_ui_width(ui) - 2.0f * MARGIN - 2.0f * PAD;
    float width = widest < room ? widest : room;
    float height = 4.0f * line_height + 3.0f * LINE_GAP;
    float x = std::floor((touch_ui_width(ui) - width) / 2.0f) - PAD;   // over the picture, clear of the shoulders
    float y = top + MARGIN;
    touch_ui_rect(ui, x, y, width + 2.0f * PAD, height + 2.0f * PAD, retro_ui_color_with_alpha(BLACK, BACKDROP));
    for (int32_t i = 0; i < 4; i++)
    {
        touch_ui_text_fit(ui, x + PAD, y + PAD + static_cast<float>(i) * (line_height + LINE_GAP), width, lines[i], colors[i],
                          TouchText::normal);
    }
}
