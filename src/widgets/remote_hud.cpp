// REMOTE PLAY's HUD: retroui's stats_hud with this app's numbers and words (remote_hud.h).

#include "remote_hud.h"

#include <cmath>
#include <cstdio>
#include <cstring>

#include "hud_squares.h"
#include "piccoletto_settings.h"
#include "piccoletto_text.h"
#include "stream_stats.h"
#include "touch_fingers.h"

// `text` after what `out` holds, cut to its size (on a UTF-8 character's start).
static void append(char* out, size_t size, const char* text)
{
    size_t used = std::strlen(out);
    size_t length = std::strlen(text);
    if (used + length >= size)
    {
        length = size - 1 - used;
        while (length > 0 && (static_cast<unsigned char>(text[length]) & 0xC0u) == 0x80u)
        {
            length--;   // (not inside a character)
        }
    }
    std::memcpy(out + used, text, length);
    out[used + length] = '\0';
}

// The level from what REMOTE PLAY measures: the ping and loss of the link,
// and the frames that arrived whole against those the host says it sent
// (once it sends its numbers; an older piccolo doesn't).
static StatsHudLevel link_level(const PadLink* link)
{
    StatsHudSignal signal;
    signal.ready = link->state == LinkShown::ready;
    signal.ping_ms = link->ping_ms;
    signal.loss = link->loss;
    double sent = link->host_sent_fps_100 / 100.0;
    signal.sent_known = link->streaming && link->host_known && sent > 0.0;
    signal.arriving = signal.sent_known ? static_cast<float>(static_cast<double>(link->fps) / sent) : 1.0f;
    return stats_hud_level(&signal);
}

// The card's lines past the losses. The limit is the last one: it has a color.
constexpr uint32_t LINE_RENDERER  = 0;
constexpr uint32_t LINE_LATENCY   = 1;
constexpr uint32_t LINE_HERE      = 2;
constexpr uint32_t LINE_HOST      = 3;
constexpr uint32_t LINE_HOST_WORK = 4;
constexpr uint32_t LINE_LIMIT     = STATS_HUD_MORE - 1;
static_assert(STATS_HUD_COLUMNS == STREAM_LATENCY_COLUMNS, "the graph takes the latency's columns");
static_assert(LINE_LIMIT == LINE_HOST_WORK + 1, "the limit goes right after the host's work");

// The whole latency and its graph; nothing while it isn't known (an older
// piccolo, or only watching).
static void fill_latency(StatsHudCard* card, const Localization* strings, const PadLink* link)
{
    if (link->latency_ms <= 0.0f)
    {
        return;
    }
    char number[16];
    std::snprintf(number, sizeof(number), "%.0f", static_cast<double>(link->latency_ms));
    std::snprintf(card->more[LINE_LATENCY], sizeof(card->more[LINE_LATENCY]), piccoletto_text(strings, Str::stats_latency), number);
    card->graph_label = piccoletto_text(strings, Str::stats_last_second);
    card->graph_after = LINE_LATENCY + 1;
    card->graph_usual_ms = link->latency_ms;
    std::memcpy(card->graph_ms, link->latency_columns, sizeof(card->graph_ms));
}

// TIMING's lines: the latency, this device's decoding, the host's last second,
// and which side is slow.
static void fill_timing(StatsHudCard* card, const Localization* strings, const PadLink* link, double game_fps)
{
    fill_latency(card, strings, link);
    char number[2][16] = {};
    std::snprintf(number[0], sizeof(number[0]), "%.2f", link->decode_us / 1000.0);
    std::snprintf(card->more[LINE_HERE], sizeof(card->more[LINE_HERE]), piccoletto_text(strings, Str::stats_here), number[0],
                  static_cast<unsigned>(link->not_shown));
    if (!link->host_known)
    {
        std::snprintf(card->more[LINE_HOST], sizeof(card->more[LINE_HOST]), "%s", piccoletto_text(strings, Str::stats_host_unknown));
        return;
    }
    std::snprintf(number[0], sizeof(number[0]), "%.1f", link->host_game_fps_100 / 100.0);
    std::snprintf(number[1], sizeof(number[1]), "%.1f", link->host_sent_fps_100 / 100.0);
    std::snprintf(card->more[LINE_HOST], sizeof(card->more[LINE_HOST]), piccoletto_text(strings, Str::stats_host), number[0], number[1]);
    std::snprintf(number[0], sizeof(number[0]), "%.2f", link->host_code_us / 1000.0);
    std::snprintf(card->more[LINE_HOST_WORK], sizeof(card->more[LINE_HOST_WORK]), piccoletto_text(strings, Str::stats_host_work), number[0],
                  static_cast<unsigned>(link->host_skipped));
    Str limit = Str::stats_limit_unknown;
    switch (stream_stats_limit(link, game_fps))
    {
        case StreamLimit::unknown: break;
        case StreamLimit::none:    limit = Str::stats_limit_none; card->more_tone = StatsHudTone::good; break;
        case StreamLimit::host:    limit = Str::stats_limit_host; card->more_tone = StatsHudTone::worse; break;
        case StreamLimit::network: limit = Str::stats_limit_network; card->more_tone = StatsHudTone::worse; break;
    }
    std::snprintf(card->more[LINE_LIMIT], sizeof(card->more[LINE_LIMIT]), "%s", piccoletto_text(strings, limit));
}

void remote_hud_fill(StatsHudCard* card, uint32_t statistics, const Localization* strings, const PadLink* link, int32_t port,
                     HudRole role, const char* console, double game_fps, const char* renderer)
{
    *card = StatsHudCard{};
    card->level = link_level(link);
    card->button_lines = statistics == STATISTICS_TIMING ? 3u : statistics == STATISTICS_FPS ? 1u : 2u;
    if (statistics == STATISTICS_FPS)
    {
        if (link->state == LinkShown::ready && link->streaming)
        {
            std::snprintf(card->ping, sizeof(card->ping), piccoletto_text(strings, Str::hud_fps), static_cast<unsigned>(link->fps));
        }
        else
        {
            std::snprintf(card->ping, sizeof(card->ping), "\xE2\x80\xA6");
        }
        return;
    }
    bool on_port = role != HudRole::watching && port >= 1 && port <= static_cast<int32_t>(STATS_HUD_PORTS);
    card->port_lit = on_port ? port - 1 : -1;
    if (role == HudRole::watching)
    {
        std::snprintf(card->who, sizeof(card->who), "%s", piccoletto_text(strings, Str::hud_watching));
    }
    else if (!on_port)
    {
        std::snprintf(card->who, sizeof(card->who), "%s", piccoletto_text(strings, Str::hud_no_port));
    }
    else
    {
        Str who = role == HudRole::guest ? Str::hud_guest_port : Str::hud_port;
        std::snprintf(card->who, sizeof(card->who), piccoletto_text(strings, who), static_cast<int>(port));
    }
    if (console != nullptr && console[0] != '\0')
    {
        append(card->who, sizeof(card->who), " · ");
        append(card->who, sizeof(card->who), console);
    }

    if (link->state != LinkShown::ready)
    {
        // (CONNECTING itself shows over the picture: held_connecting.)
        std::snprintf(card->ping, sizeof(card->ping), "%s",
                      link->state == LinkShown::connecting ? "…" : piccoletto_text(strings, Str::home_offline));
        return;
    }
    char loss[16];
    if (link->loss > 0.0f)
    {
        std::snprintf(loss, sizeof(loss), "%.1f%%", static_cast<double>(link->loss) * 100.0);
    }
    else
    {
        std::snprintf(loss, sizeof(loss), "0%%");
    }
    std::snprintf(card->ping, sizeof(card->ping), piccoletto_text(strings, Str::hud_ping), static_cast<unsigned>(link->ping_ms), loss);
    if (!link->streaming)
    {
        return;
    }
    char mbps[16];
    std::snprintf(mbps, sizeof(mbps), "%.1f", static_cast<double>(link->kbps) / 1000.0);
    std::snprintf(card->rate, sizeof(card->rate), piccoletto_text(strings, Str::hud_rate), static_cast<unsigned>(link->fps), mbps);
    // Lost frames and audio gaps get their own line, only while there are any.
    char lost[24] = {};
    char gaps[24] = {};
    if (link->lost > 0)
    {
        std::snprintf(lost, sizeof(lost), piccoletto_text(strings, Str::hud_lost), static_cast<unsigned>(link->lost));
    }
    if (link->audio_gaps > 0)
    {
        std::snprintf(gaps, sizeof(gaps), piccoletto_text(strings, Str::hud_gaps), static_cast<unsigned>(link->audio_gaps));
    }
    append(card->extra, sizeof(card->extra), lost);
    if (lost[0] != '\0' && gaps[0] != '\0')
    {
        append(card->extra, sizeof(card->extra), " · ");
    }
    append(card->extra, sizeof(card->extra), gaps);
    std::snprintf(card->more[LINE_RENDERER], sizeof(card->more[LINE_RENDERER]), piccoletto_text(strings, Str::stats_renderer), renderer);
    if (statistics == STATISTICS_TIMING)
    {
        fill_timing(card, strings, link, game_fps);
    }
}

uint32_t remote_hud_next_level(uint32_t statistics)
{
    return statistics >= STATISTICS_TIMING ? STATISTICS_FPS : statistics + 1;
}

// --- The card's place ---------------------------------------------------------

constexpr float DRAG_FROM = 3.0f;   // retro pixels a finger moves before the card follows (else a tap), as piccolo's

// Where a dragged card can be: the whole screen, the picture's edges or not.
static StatsHudRect drag_room(const TouchUi* ui)
{
    StatsHudRect room;
    room.x = STATS_HUD_MARGIN;
    room.y = STATS_HUD_MARGIN;
    room.width = touch_ui_width(ui) - 2.0f * STATS_HUD_MARGIN;
    room.height = touch_ui_height(ui) - 2.0f * STATS_HUD_MARGIN;
    return room;
}

static float share_of(float value, float from, float length)
{
    float share = length > 0.0f ? (value - from) / length : 0.0f;
    share = share < 0.0f ? 0.0f : share;
    return share > 1.0f ? 1.0f : share;
}

// The card's top left at `spot`, inside the screen, and under the squares (or
// over them, at the bottom) where it would cover them.
static void place_at_spot(const TouchUi* ui, const HudSpot* spot, const StatsHudRect* squares, StatsHudRect* card)
{
    StatsHudRect room = drag_room(ui);
    float across = room.width > card->width ? room.width - card->width : 0.0f;
    card->x = std::floor(room.x + spot->x * across);
    float y = std::floor(room.y + spot->y * room.height);
    float bottom = room.y + room.height;
    card->y = stats_hud_card_top(y, room.y, bottom, card->height);
    bool beside = card->x < squares->x + squares->width && card->x + card->width > squares->x;
    if (beside && card->y < squares->y + squares->height && card->y + card->height > squares->y)
    {
        card->y = stats_hud_card_top(stats_hud_card_clear(squares, room.y, bottom, card->height), room.y, bottom, card->height);
    }
}

static bool inside(const StatsHudRect* rect, float x, float y)
{
    return x >= rect->x && x < rect->x + rect->width && y >= rect->y && y < rect->y + rect->height;
}

// The level's button: a finger that goes down on it has it until it comes up;
// up still on it, it's pressed.
static void press_button(RemoteHud* hud, const TouchUi* ui, int32_t count, const PadFrame* frame, const PadLayout* pad)
{
    static const char* const BUTTON_OWNER = "hud level";   // TouchFinger::owner, compared by address
    float scale = static_cast<float>(ui->scale);
    hud->button_held = false;
    hud->next_level = false;
    for (int32_t i = 0; i < count; i++)
    {
        TouchFinger* finger = &ui->fingers->fingers[i];
        float x = finger->x / scale;
        float y = finger->y / scale;
        bool on_it = inside(&hud->button, x, y);
        if (on_it && finger->began && finger->owner == nullptr && (pad == nullptr || !pad_layout_part_at(frame, pad, x, y)))
        {
            finger->owner = BUTTON_OWNER;
        }
        if (finger->owner == BUTTON_OWNER && on_it)
        {
            hud->button_held = hud->button_held || !finger->lifted;
            hud->next_level = hud->next_level || finger->lifted;
        }
    }
}

void remote_hud_drag(RemoteHud* hud, const TouchUi* ui, const PadFrame* frame, const PadLayout* pad)
{
    static const char* const CARD_OWNER = "hud";   // TouchFinger::owner, compared by address
    HudDrag* drag = &hud->drag;
    const StatsHudRect* card = &hud->place;
    hud->dropped = false;
    // (No fingers: the menu opened over it. No card: nothing to hold.)
    int32_t count = ui->fingers != nullptr && hud->statistics != STATISTICS_OFF ? ui->fingers->count : 0;
    press_button(hud, ui, count, frame, pad);
    float scale = static_cast<float>(ui->scale);
    const TouchFinger* holder = nullptr;
    for (int32_t i = 0; i < count && holder == nullptr; i++)
    {
        TouchFinger* finger = &ui->fingers->fingers[i];
        float x = finger->x / scale;
        float y = finger->y / scale;
        bool on_it = inside(card, x, y);
        if (on_it && finger->began && finger->owner == nullptr && (pad == nullptr || !pad_layout_part_at(frame, pad, x, y)))
        {
            finger->owner = CARD_OWNER;
            *drag = HudDrag{};
            drag->grab_x = x - card->x;
            drag->grab_y = y - card->y;
            drag->start_x = x;
            drag->start_y = y;
        }
        holder = finger->owner == CARD_OWNER ? finger : nullptr;
    }
    if (holder != nullptr)
    {
        float x = holder->x / scale;
        float y = holder->y / scale;
        drag->moving = drag->moving || std::fabs(x - drag->start_x) > DRAG_FROM || std::fabs(y - drag->start_y) > DRAG_FROM;
        if (drag->moving)
        {
            StatsHudRect room = drag_room(ui);
            drag->spot.x = share_of(x - drag->grab_x, room.x, room.width - card->width);
            drag->spot.y = share_of(y - drag->grab_y, room.y, room.height);
        }
        if (!holder->lifted)
        {
            return;
        }
    }
    // Let go, or the finger is gone without a lift seen: it stays where it was.
    hud->dropped = drag->moving;
    drag->moving = false;
}

void remote_hud_draw_card(RemoteHud* hud, const TouchUi* ui, float x, float y, float width, float height)
{
    hud->place = StatsHudRect{};
    hud->button = StatsHudRect{};
    if (hud->statistics == STATISTICS_OFF)
    {
        return;
    }
    StatsHudRect picture;
    picture.x = x;
    picture.y = y;
    picture.width = width;
    picture.height = height;
    hud->card.button_held = hud->button_held;
    StatsHudRect card;
    stats_hud_card_size(ui, &hud->card, &card.width, &card.height);
    if (hud->drag.moving || hud->dropped)
    {
        place_at_spot(ui, &hud->drag.spot, &hud->squares, &card);
    }
    else if (hud->custom)
    {
        place_at_spot(ui, &hud->spot, &hud->squares, &card);
    }
    else
    {
        stats_hud_place(hud->corner, &picture, &hud->squares, card.width, card.height, &card.x, &card.y);
    }
    hud->place = card;
    hud->button = stats_hud_card_button(ui, &hud->card, card.x, card.y);
    stats_hud_card_draw(ui, &hud->card, card.x, card.y);
}

uint32_t remote_hud_square_count(const RemoteHud* hud)
{
    return hud->pad_square ? 4u : 3u;
}

NavRequest remote_hud_draw_squares(const RemoteHud* hud, const TouchUi* ui, const StatsHudSquaresLook* look, bool touch_shown, bool playing)
{
    NavRequest action = NavRequest::none;
    float width = touch_ui_width(ui);
    // It points where the others go: to the edge while they show, back from it when they don't.
    StatsHudRect arrow = hud_squares_arrow(&hud->row, width);
    if (stats_hud_arrow_square(ui, look, playing ? "##hud_fold" : nullptr, &arrow, hud_squares_left(&hud->row, width) != hud->folded))
    {
        action = NavRequest::fold_squares;
    }
    if (hud->folded)
    {
        return action;
    }
    uint32_t index = 0;
    if (hud->pad_square)
    {
        StatsHudRect pad = hud_squares_square(&hud->row, width, index++);
        if (stats_hud_pad_square(ui, look, playing ? "##hud_pad" : nullptr, &pad, touch_shown))
        {
            action = NavRequest::touch_controls;
        }
    }
    StatsHudRect turn = hud_squares_square(&hud->row, width, index++);
    if (stats_hud_rotate_square(ui, look, playing ? "##hud_rotate" : nullptr, &turn))
    {
        action = NavRequest::rotate;
    }
    StatsHudRect signal = hud_squares_square(&hud->row, width, index++);
    if (stats_hud_square(ui, look, playing ? "##hud_square" : nullptr, &signal, &hud->card.level, hud->statistics != STATISTICS_OFF))
    {
        action = NavRequest::hud;
    }
    StatsHudRect menu = hud_squares_square(&hud->row, width, index);
    if (stats_hud_menu_square(ui, look, playing ? "##hud_menu" : nullptr, &menu))
    {
        action = NavRequest::menu;
    }
    return action;
}
