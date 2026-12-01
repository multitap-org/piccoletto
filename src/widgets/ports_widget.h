#pragma once

// Who plays on the host's ports, drawn with retroui's ports_view (the same
// as piccolo's; Andrés, 2026-11-20). Replaces the old DEVICES overlay.
//
//   TABS   over GAMEPAD and REMOTE PLAY, at the bottom left, every access
//          level (read only: the host's list comes with devices_watch).
//          When the list changes, the tabs rise (the changed ports whole; a
//          device that left greyed on its old port) and go down ~3 s later.
//   BOARD  DEVICES (SETTINGS granted, from the quick menu): tap a device to pick it,
//          tap another port to move it there, DONE closes. As piccolo's, the
//          moves are staged (the board shows where they go) and sent to the
//          host (device_port) when DEVICES closes, by DONE or back.
//
// The list is the host's (hosts->ports.devices): its controllers, on a port or
// connected on none (ports == 0: the board's DISABLED column, piccolo's OUT,
// where a device can be moved too; an older host lists only those on a port,
// and then it stays empty). This phone's pads are marked, with this link's ping.

#include <cstdint>
#include <vector>

#include "localization.h"
#include "net_settings.h"
#include "pad_link.h"
#include "ports_view.h"
#include "screens.h"
#include "touch_ui.h"

constexpr uint32_t PORTS_WIDGET_PORTS = 4;   // the host's ports (the list doesn't say how many)

// A move waiting for DEVICES to close: that device to `port` (-1 = on none).
struct PortsStagedMove
{
    uint32_t controller = 0;
    uint32_t device = 0;
    int8_t   port = -1;
};

struct PortsWidget
{
    PortsView              view;
    bool                   known = false;   // a list arrived (the summaries are taken)
    uint64_t               summary[PORTS_WIDGET_PORTS] = {};
    uint64_t               out_summary = 0;   // DISABLED's (no tab: it only redraws the board's column)
    std::vector<NetDevice> last;            // the list last seen (to grey who left)
    // DEVICES' board (ports_widget_open / _close).
    bool                         open = false;
    std::vector<PortsStagedMove> staged;              // the moves, sent when it closes
    bool                         staged_dirty = false;   // the board's columns are drawn again
    uint64_t                     board_summary = 0;      // the host's list as the board last drew it
    bool                         refresh = false;        // closed: the columns from the host's list again
};

// Every frame in GAMEPAD / REMOTE PLAY: the host's list (`known`: it came),
// this link (its ping on this phone's pads).
void ports_widget_update(PortsWidget* widget, const std::vector<NetDevice>* devices, bool known, const PadLink* link,
                          uint64_t now_ms);

// Nothing shown, nothing remembered (out of the modes, or offline).
void ports_widget_reset(PortsWidget* widget);

// The tabs, in front of the screen; `hidden` while something covers it.
void ports_widget_draw_tabs(PortsWidget* widget, const TouchUi* ui, const Localization* strings, bool hidden, uint64_t now_ms);

// DEVICES opens: nothing staged. `pick_first` (a real gamepad drives it):
// port 1's first gamepad picked (else whoever is first there), as piccolo's;
// else nothing picked (a finger picks).
void ports_widget_open(PortsWidget* widget, const std::vector<NetDevice>* devices, bool pick_first);

// DEVICES closes (DONE, back): the staged moves go to *moves (the app sends
// them), the board's columns go back to the host's list.
void ports_widget_close(PortsWidget* widget, std::vector<PortsStagedMove>* moves);

// DEVICES. A move tapped is staged. Returns NavRequest::devices when DONE closes it.
NavRequest ports_widget_draw_board(PortsWidget* widget, const TouchUi* ui, const Localization* strings, uint64_t now_ms,
                                   const std::vector<NetDevice>* devices, bool known);
