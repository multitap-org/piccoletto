#pragma once

// HOME's title bar icons, top right: + (PAIR A DEVICE, with how many unpaired
// devices were found), rotate, ☰. The left side is the screen's (the name on
// HOME). And the pads' status in the bottom left corner of GAMEPAD and REMOTE
// PLAY: the port's LEDs and the ping. (The pads have no title bar: the quick
// menu's arrow is theirs, quick_menu.h.)

#include <cstddef>
#include <cstdint>

#include "localization.h"
#include "pad_link.h"
#include "screens.h"
#include "touch_header.h"
#include "touch_ui.h"

// Its place and sizes are retroui's touch header (touch_header.h: touch_header_y,
// touch_header_bottom, TOUCH_HEADER_ICON), as piccolo's phone HOME.
constexpr int32_t TITLE_BAR_ICONS = 3;

// Draws the three icons. `pair_enabled` false: + is drawn off and takes no
// taps. `found_count` > 0 puts that number by the +.
NavRequest title_bar_icons(const TouchUi* ui, bool pair_enabled, int32_t found_count);

// Four LEDs, the port's one lit (ports 1..4), like a console pad's player
// lights. (x, y) is the top left; returns their width.
constexpr int32_t TITLE_BAR_PORTS = 4;
float title_bar_port_leds(const TouchUi* ui, float x, float y, int32_t port);

// The ping as three bars (Andrés): under 16 ms three green, under 48 ms two
// yellow, else one red; all dim while connecting or offline. Then the ms
// and the packet loss ("20 MS 0%"), "…" while connecting or OFFLINE.
// REMOTE PLAY adds the stream's part ("60 FPS 11.9 MBPS · DELAY 7") unless
// `with_stream` is false (portrait's second line, title_bar_stream_text).
// Returns the width.
float title_bar_ping(const TouchUi* ui, const Localization* strings, float x, float y, const PadLink* link, bool with_stream,
                     uint32_t text_argb);
float title_bar_ping_width(const TouchUi* ui, const Localization* strings, const PadLink* link, bool with_stream);

// Only the stream's part of the ping's text ("" when not streaming).
void title_bar_stream_text(const Localization* strings, const PadLink* link, char* out, size_t capacity);

// The pads' status in the screen's bottom left corner: the port LEDs and the ping.
void title_bar_pad_status(const TouchUi* ui, const Localization* strings, int32_t port, const PadLink* link, uint32_t text_argb);
