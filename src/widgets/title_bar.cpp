// HOME's title bar icons and the pads' status (the port's LEDs and the ping)
// in the bottom left corner (title_bar.h).

#include "title_bar.h"

#include <cmath>
#include <cstdio>

#include "piccoletto_text.h"
#include "pixel_font_imgui.h"   // PIXEL_FONT_UTF8_MENU, _ROTATE, _ARROW_LEFT
#include "port_indicators.h"

// The number of unpaired devices found, small, at the +'s top right.
static void draw_found_badge(const TouchUi* ui, float x, float y, int32_t found_count)
{
    const RetroUiPalette* palette = &ui->palette;
    char count[16];
    std::snprintf(count, sizeof(count), "%d", static_cast<int>(found_count));
    float text_width = touch_ui_text_width(ui, count, TouchText::normal);
    float badge_width = text_width + 4.0f;
    float badge_height = 9.0f;
    float badge_x = std::floor(x + TOUCH_HEADER_ICON - badge_width);
    touch_ui_rect(ui, badge_x, y, badge_width, badge_height, palette->highlight);
    touch_ui_text(ui, badge_x + 2.0f, touch_ui_centered_text_y(ui, y, badge_height, TouchText::normal), count,
                  palette->text_highlight, TouchText::normal);
}

NavRequest title_bar_icons(const TouchUi* ui, bool pair_enabled, int32_t found_count)
{
    const RetroUiPalette* palette = &ui->palette;
    NavRequest action = NavRequest::none;
    float x = touch_header_icons_x(ui, TITLE_BAR_ICONS);
    float y = touch_header_y(ui);
    if (pair_enabled)
    {
        if (touch_header_icon(ui, "##title_pair", 0, TITLE_BAR_ICONS, "+"))
        {
            action = NavRequest::pair;
        }
        if (found_count > 0)
        {
            draw_found_badge(ui, x, y, found_count);
        }
    }
    else
    {
        // Off: the same glyph in the disabled color, nothing to tap.
        float text_width = touch_ui_text_width(ui, "+", TouchText::big);
        touch_ui_text(ui, std::floor(x + (TOUCH_HEADER_ICON - text_width) * 0.5f),
                      touch_ui_centered_text_y(ui, y, TOUCH_HEADER_ICON, TouchText::big), "+", palette->text_disabled, TouchText::big);
    }
    if (touch_header_icon(ui, "##title_rotate", 1, TITLE_BAR_ICONS, PIXEL_FONT_UTF8_ROTATE))
    {
        action = NavRequest::rotate;
    }
    if (touch_header_icon(ui, "##title_menu", 2, TITLE_BAR_ICONS, PIXEL_FONT_UTF8_MENU))
    {
        action = NavRequest::menu;
    }
    return action;
}

// The LEDs and the ping bars: retroui's port_indicators.h (piccolo's tabs draw the same).
float title_bar_port_leds(const TouchUi* ui, float x, float y, int32_t port)
{
    float block = static_cast<float>(ui->scale);
    float width = port_indicators_draw_leds(std::floor(x * block), std::floor((y + 2.0f) * block), block, TITLE_BAR_PORTS, port - 1,
                                            ui->palette.panel_dark);
    return width / block;
}

// REMOTE PLAY's part of the text: frames a second and the stream's rate,
// HEADLESS MODE, the host's frame delay, and losses when there are any.
void title_bar_stream_text(const Localization* strings, const PadLink* link, char* out, size_t capacity)
{
    out[0] = '\0';
    if (link->state != LinkShown::ready || !link->streaming)
    {
        return;
    }
    int written = std::snprintf(out, capacity, "%u FPS %.1f MBPS", static_cast<unsigned>(link->fps),
                                static_cast<double>(link->kbps) / 1000.0);
    char* rest = out;
    size_t room = capacity;
    int more = written;
    // HEADLESS MODE: the host's window is hidden, the game is here.
    if (more > 0 && static_cast<size_t>(more) < room && link->headless)
    {
        rest += more;
        room -= static_cast<size_t>(more);
        more = std::snprintf(rest, room, " · %s", piccoletto_text(strings, Str::status_headless));
    }
    // The host's frame delay for this stream (stream_tuning), when it said.
    if (more > 0 && static_cast<size_t>(more) < room && link->delay_ms >= 0)
    {
        rest += more;
        room -= static_cast<size_t>(more);
        more = std::snprintf(rest, room, " · %s %d", piccoletto_text(strings, Str::status_delay), static_cast<int>(link->delay_ms));
    }
    if (more > 0 && static_cast<size_t>(more) < room)
    {
        rest += more;
        room -= static_cast<size_t>(more);
        // Only when there are any: frames lost, audio filled in.
        if (link->lost > 0 && link->audio_gaps > 0)
        {
            std::snprintf(rest, room, " %u %s %u %s", static_cast<unsigned>(link->lost), piccoletto_text(strings, Str::status_lost),
                          static_cast<unsigned>(link->audio_gaps), piccoletto_text(strings, Str::status_gaps));
        }
        else if (link->lost > 0)
        {
            std::snprintf(rest, room, " %u %s", static_cast<unsigned>(link->lost), piccoletto_text(strings, Str::status_lost));
        }
        else if (link->audio_gaps > 0)
        {
            std::snprintf(rest, room, " %u %s", static_cast<unsigned>(link->audio_gaps), piccoletto_text(strings, Str::status_gaps));
        }
    }
}

// The text after the bars (the units, MS, FPS and MBPS, the same in every
// language); without REMOTE PLAY's part when `with_stream` is false.
static void ping_text(const Localization* strings, const PadLink* link, bool with_stream, char* out, size_t capacity)
{
    if (link->state == LinkShown::ready)
    {
        // The loss rounded; a little but not none says "<1%".
        float percent = link->loss * 100.0f;
        int written = 0;
        if (percent > 0.0f && percent < 1.0f)
        {
            written = std::snprintf(out, capacity, "%u MS <1%%", static_cast<unsigned>(link->ping_ms));
        }
        else
        {
            written = std::snprintf(out, capacity, "%u MS %u%%", static_cast<unsigned>(link->ping_ms),
                                    static_cast<unsigned>(percent + 0.5f));
        }
        char stream[96];
        title_bar_stream_text(strings, link, stream, sizeof(stream));
        if (with_stream && stream[0] != '\0' && written > 0 && static_cast<size_t>(written) < capacity)
        {
            std::snprintf(out + written, capacity - static_cast<size_t>(written), " · %s", stream);
        }
    }
    else
    {
        // (CONNECTING would run into SELECT on a landscape pad.)
        std::snprintf(out, capacity, "%s", link->state == LinkShown::connecting ? "…" : piccoletto_text(strings, Str::home_offline));
    }
}

constexpr float BARS_WIDTH = static_cast<float>(PING_BARS) * PING_BAR_WIDTH +
                             static_cast<float>(PING_BARS - 1) * PING_BAR_GAP + 5.0f;   // with the gap before the text

float title_bar_ping_width(const TouchUi* ui, const Localization* strings, const PadLink* link, bool with_stream)
{
    char text[160];
    ping_text(strings, link, with_stream, text, sizeof(text));
    return BARS_WIDTH + touch_ui_text_width(ui, text, TouchText::normal);
}

float title_bar_ping(const TouchUi* ui, const Localization* strings, float x, float y, const PadLink* link, bool with_stream,
                     uint32_t text_argb)
{
    // Rising bars, bottoms level with the letters' (rows 2..6 of the cell).
    float block = static_cast<float>(ui->scale);
    port_indicators_draw_ping(std::floor(x * block), std::floor((y + 7.0f) * block), block, link->state == LinkShown::ready, link->ping_ms,
                              ui->palette.panel_dark);
    char text[160];
    ping_text(strings, link, with_stream, text, sizeof(text));
    return BARS_WIDTH + touch_ui_text(ui, x + BARS_WIDTH, y, text, text_argb, TouchText::normal);
}

void title_bar_pad_status(const TouchUi* ui, const Localization* strings, int32_t port, const PadLink* link, uint32_t text_argb)
{
    float x = TOUCH_HEADER_MARGIN;
    float y = touch_ui_height(ui) - TOUCH_HEADER_MARGIN - touch_ui_text_height(ui, TouchText::normal);
    x += title_bar_port_leds(ui, x, y, port) + 6.0f;
    title_bar_ping(ui, strings, x, y, link, true, text_argb);
}
