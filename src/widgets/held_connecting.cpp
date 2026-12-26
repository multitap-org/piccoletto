// CONNECTING and RECONNECTING over the modes (held_connecting.h).

#include "held_connecting.h"

#include "net_timing.h"
#include "piccoletto_text.h"
#include "retro_ui.h"   // retro_ui_color_with_alpha
#include "stats_hud.h"
#include "stream_view.h"
#include "touch_ui.h"

// GAMEPAD's drawn noise: this many dots, each this big (retro pixels).
constexpr uint32_t NOISE_DOTS = 700;
constexpr float    NOISE_DOT = 2.0f;
constexpr float    DIM = 0.45f;          // the pad dimmed behind it
constexpr float    BEAM_HEIGHT = 0.12f;  // of the screen
constexpr float    BEAM_ALPHA = 0.3f;
constexpr uint32_t WHITE = 0xFFFFFFFFu;
constexpr uint32_t BLACK = 0xFF000000u;

void held_connecting_update(HeldConnecting* held, uint32_t silent_ms, uint32_t ping_ms, bool connected, bool picture,
                            uint64_t now_ms)
{
    if (!connected && !held->leaving)
    {
        *held = HeldConnecting{};
        return;
    }
    if (!held->connected)
    {
        held->connected = true;
        if (picture)
        {
            vhs_effect_start(&held->vhs, VhsMode::connecting, now_ms);
        }
    }
    bool silent = silent_ms >= NET_SESSION_SILENT_MS && !held->leaving;
    vhs_effect_hold(&held->vhs, VhsMode::reconnecting, silent, now_ms);
    if (silent)
    {
        // The marker runs down to the left with the time that is left.
        uint32_t hold_ms = NET_SESSION_HOLD_MS - NET_SESSION_SILENT_MS;
        float gone = static_cast<float>(silent_ms - NET_SESSION_SILENT_MS) / static_cast<float>(hold_ms);
        held->vhs.marker = gone < 1.0f ? 1.0f - gone : 0.0f;
        held->facts.ping_ms = silent_ms;
        held->facts.seconds_left = vhs_seconds_left(silent_ms, NET_SESSION_HOLD_MS);
    }
    else if (held->vhs.mode == VhsMode::reconnecting)
    {
        held->facts.ping_ms = ping_ms;   // heard again: what it measures now, while the words go
        held->facts.seconds_left = 0;
    }
    vhs_effect_update(&held->vhs, now_ms, &held->params);
}

void held_connecting_again(HeldConnecting* held, uint64_t now_ms)
{
    if (held->connected && !held->leaving && held->vhs.mode != VhsMode::reconnecting)
    {
        vhs_effect_start(&held->vhs, VhsMode::connecting, now_ms);
    }
}

void held_connecting_leave(HeldConnecting* held, uint64_t now_ms)
{
    held->leaving = true;
    held->connected = true;
    vhs_effect_start(&held->vhs, VhsMode::connecting, now_ms);
}

bool held_connecting_shown(const HeldConnecting* held)
{
    return held->vhs.mode != VhsMode::none;
}

// A small pseudo-random sequence for the dots (the same pattern for a seed).
static uint32_t next_random(uint32_t* state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

static void draw_noise(const VhsParams* params, const TouchUi* ui, float width, float height)
{
    float level = params->level;
    touch_ui_rect(ui, 0.0f, 0.0f, width, height, retro_ui_color_with_alpha(BLACK, DIM * level));
    uint32_t state = static_cast<uint32_t>(params->seed) * 2654435761u + 1u;
    uint32_t dots = static_cast<uint32_t>(static_cast<float>(NOISE_DOTS) * level);
    for (uint32_t i = 0; i < dots; i++)
    {
        float x = static_cast<float>(next_random(&state) % 10000u) / 10000.0f * width;
        float y = static_cast<float>(next_random(&state) % 10000u) / 10000.0f * height;
        float alpha = 0.3f + 0.5f * static_cast<float>(next_random(&state) % 100u) / 100.0f;
        touch_ui_rect(ui, x, y, NOISE_DOT, NOISE_DOT, retro_ui_color_with_alpha(WHITE, alpha * level));
    }
    // The bright band going down.
    float bottom = params->beam_y * height;
    float top = bottom - BEAM_HEIGHT * height;
    top = top > 0.0f ? top : 0.0f;
    bottom = bottom < height ? bottom : height;
    if (bottom > top)
    {
        touch_ui_rect(ui, 0.0f, top, width, bottom - top, retro_ui_color_with_alpha(WHITE, BEAM_ALPHA * params->beam_white * level));
    }
}

void held_connecting_draw(const HeldConnecting* held, const TouchUi* ui, const Localization* strings, const StreamView* picture,
                          const StatsHudRect* squares)
{
    if (!held_connecting_shown(held))
    {
        return;
    }
    StatsHudRect place;
    place.width = touch_ui_width(ui);
    place.height = touch_ui_height(ui);
    if (picture == nullptr)
    {
        draw_noise(&held->params, ui, place.width, place.height);
    }
    else
    {
        place.x = picture->shown_x;
        place.y = picture->shown_y;
        place.width = picture->shown_width;
        place.height = picture->shown_height;
    }
    if (held->leaving)
    {
        return;
    }
    if (picture != nullptr && squares != nullptr)
    {
        float under = squares->y + squares->height;
        bool cross = place.x + place.width > squares->x && place.y + place.height > squares->y && place.y < under;
        if (cross && squares->y > place.y + place.height * 0.5f)
        {
            place.height = squares->y - place.y;   // they are at the bottom
        }
        else if (cross)
        {
            place.height -= under - place.y;
            place.y = under;
        }
    }
    VhsOsdWords words;
    words.play = piccoletto_text(strings, Str::vhs_play);
    words.pause = piccoletto_text(strings, Str::vhs_pause);
    words.connecting = piccoletto_text(strings, Str::vhs_connecting);
    words.reconnecting = piccoletto_text(strings, Str::vhs_reconnecting);
    words.weak_signal = piccoletto_text(strings, Str::vhs_weak_signal);
    words.ping = piccoletto_text(strings, Str::vhs_ping);
    VhsOsd osd;
    float scale = static_cast<float>(ui->scale);
    osd.x = place.x * scale;
    osd.y = place.y * scale;
    osd.width = place.width * scale;
    osd.height = place.height * scale;
    vhs_osd_fill(&osd, &held->vhs, &words, &held->facts);
    vhs_osd_draw(&osd, ui->font);
}
