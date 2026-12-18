// CONNECTING held over the modes (held_connecting.h).

#include "held_connecting.h"

#include <cstdio>

#include "net_timing.h"
#include "piccoletto_text.h"
#include "retro_ui.h"   // retro_ui_color_with_alpha
#include "touch_ui.h"

// GAMEPAD's drawn noise: this many dots at full noise (CONNECTING's 0.4),
// each this big (retro pixels).
constexpr uint32_t NOISE_DOTS = 700;
constexpr float    NOISE_DOT = 2.0f;
constexpr float    NOISE_FULL = 0.4f;
constexpr float    DIM = 0.45f;          // the pad dimmed behind it, at full noise
constexpr uint32_t WHITE = 0xFFFFFFFFu;
constexpr uint32_t BLACK = 0xFF000000u;

void held_connecting_update(HeldConnecting* held, uint32_t silent_ms, bool connected, uint64_t now_ms)
{
    held->params = ScreenEffectParams{};
    held->caption = ScreenEffectCaption{};
    if (!connected)
    {
        *held = HeldConnecting{};
        return;
    }
    if (!held->connected)
    {
        held->connected = true;
        held->intro = true;
        held->intro_start_ms = now_ms;
    }
    if (silent_ms >= NET_SESSION_SILENT_MS)
    {
        held->intro = false;   // the hold takes over
        held->held = true;
        held->releasing = false;
        uint64_t shown_ms = silent_ms - NET_SESSION_SILENT_MS;
        screen_effect_connecting_held_at(shown_ms, NET_SESSION_HOLD_MS - NET_SESSION_SILENT_MS, &held->params,
                                         &held->caption);
        held->seconds_left = screen_effect_seconds_left(silent_ms, NET_SESSION_HOLD_MS);
        held->release_fill = held->params.tracking_fill;   // (where the bar is if it's let go now)
        return;
    }
    if (held->held)
    {
        // Heard again: the bar goes as CONNECTING's own does.
        held->held = false;
        held->releasing = true;
        held->release_start_ms = now_ms;
    }
    if (held->releasing)
    {
        held->releasing = screen_effect_connecting_release_at(now_ms - held->release_start_ms, held->release_fill,
                                                              &held->params, &held->caption);
        return;
    }
    if (held->intro)
    {
        held->intro = screen_effect_connecting_at(now_ms - held->intro_start_ms, &held->params, &held->caption);
    }
}

bool held_connecting_shown(const HeldConnecting* held)
{
    return held->held || held->releasing || held->intro || held->tuning;
}

// A small pseudo-random sequence for the dots (the same pattern for a seed).
static uint32_t next_random(uint32_t* state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

static void draw_noise_and_bar(const ScreenEffectParams* params, const TouchUi* ui, float width, float height)
{
    float level = params->noise / NOISE_FULL;
    level = level > 1.0f ? 1.0f : level;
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
    if (params->tracking_height <= 0.0f)
    {
        return;
    }
    float bar_height = params->tracking_height * height;
    float bar_y = params->tracking_y * height - bar_height * 0.5f;
    touch_ui_rect(ui, 0.0f, bar_y, width, bar_height, retro_ui_color_with_alpha(BLACK, 0.7f));
    touch_ui_rect(ui, 0.0f, bar_y, width * params->tracking_fill, bar_height, retro_ui_color_with_alpha(WHITE, 0.25f));
}

void held_connecting_draw(const HeldConnecting* held, const TouchUi* ui, const Localization* strings, bool picture)
{
    if (!held_connecting_shown(held))
    {
        return;
    }
    float width = touch_ui_width(ui);
    float height = touch_ui_height(ui);
    if (!picture)
    {
        draw_noise_and_bar(&held->params, ui, width, height);
    }
    if (held->caption.alpha <= 0.0f)
    {
        return;
    }
    // CONNECTING… and the seconds left, on the bar (it leaves with it).
    char text[96];
    if (held->held)
    {
        std::snprintf(text, sizeof(text), "%s %u", piccoletto_text(strings, Str::stream_connecting),
                      static_cast<unsigned>(held->seconds_left));
    }
    else
    {
        std::snprintf(text, sizeof(text), "%s", piccoletto_text(strings, Str::stream_connecting));
    }
    float text_width = touch_ui_text_width(ui, text, TouchText::big);
    float text_height = touch_ui_text_height(ui, TouchText::big);
    float x = (width - text_width) * 0.5f;
    float y = held->caption.y * height - text_height * 0.5f;
    touch_ui_text(ui, x, y, text, retro_ui_color_with_alpha(WHITE, held->caption.alpha), TouchText::big);
}
