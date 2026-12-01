// Who plays on the host's ports: the tabs over the pads and DEVICES' board
// (ports_widget.h), on retroui's ports_view.

#include "ports_widget.h"

#include <cstddef>

#include "piccoletto_text.h"
#include "retro_ui.h"

// Taller chips than piccolo's: the board is tapped.
constexpr float CHIP_HEIGHT = 22.0f;

static bool on_port(const NetDevice* device, uint32_t port)
{
    return (device->ports & (1u << port)) != 0;
}

static uint32_t first_port(const NetDevice* device)
{
    for (uint32_t p = 0; p < PORTS_WIDGET_PORTS; p++)
    {
        if (on_port(device, p))
        {
            return p;
        }
    }
    return PORTS_WIDGET_PORTS;
}

static uint64_t port_summary(const std::vector<NetDevice>* devices, uint32_t port)
{
    uint64_t summary = 1469598103934665603ull;
    for (size_t i = 0; i < devices->size(); i++)
    {
        const NetDevice* device = &(*devices)[i];
        if (on_port(device, port))
        {
            summary = (summary ^ device->controller) * 1099511628211ull;
            summary = (summary ^ device->device) * 1099511628211ull;
        }
    }
    return summary;
}

// Who is on no port (DISABLED), as port_summary.
static uint64_t out_summary(const std::vector<NetDevice>* devices)
{
    uint64_t summary = 1469598103934665603ull;
    for (size_t i = 0; i < devices->size(); i++)
    {
        const NetDevice* device = &(*devices)[i];
        if (device->ports == 0)
        {
            summary = (summary ^ device->controller) * 1099511628211ull;
            summary = (summary ^ device->device) * 1099511628211ull;
        }
    }
    return summary;
}

static bool listed(const std::vector<NetDevice>* devices, const NetDevice* device)
{
    for (size_t i = 0; i < devices->size(); i++)
    {
        if ((*devices)[i].controller == device->controller && (*devices)[i].device == device->device)
        {
            return true;
        }
    }
    return false;
}

static PortsViewChip chip_for(const NetDevice* device)
{
    PortsViewChip chip;
    chip.key = device->controller;
    chip.label = device->name;
    chip.yours = device->owner == NetDeviceOwner::yours;
    chip.has_ping = chip.yours;   // only this phone's link is known here
    return chip;
}

// Every port's chips from the list (only when it changed). Greyed chips of
// devices that left stay until the tabs go down.
static void rebuild(PortsWidget* widget, const std::vector<NetDevice>* devices)
{
    // DISABLED (on no port): the board's first column, no tabs (no greyed copies).
    widget->view.out.chips.clear();
    for (size_t i = 0; i < devices->size(); i++)
    {
        if ((*devices)[i].ports == 0)
        {
            widget->view.out.chips.push_back(chip_for(&(*devices)[i]));
        }
    }
    for (uint32_t p = 0; p < PORTS_WIDGET_PORTS; p++)
    {
        PortsViewColumn* column = &widget->view.ports[p];
        std::vector<PortsViewChip> gone;
        for (size_t i = 0; i < column->chips.size(); i++)
        {
            if (column->chips[i].gone)
            {
                gone.push_back(column->chips[i]);
            }
        }
        column->chips.clear();
        for (size_t i = 0; i < devices->size(); i++)
        {
            if (on_port(&(*devices)[i], p))
            {
                column->chips.push_back(chip_for(&(*devices)[i]));
            }
        }
        for (size_t i = 0; i < gone.size(); i++)
        {
            bool back = false;   // (it came back: no grey copy)
            for (size_t c = 0; c < column->chips.size(); c++)
            {
                back = back || column->chips[c].key == gone[i].key;
            }
            if (!back)
            {
                column->chips.push_back(gone[i]);
            }
        }
    }
}

void ports_widget_reset(PortsWidget* widget)
{
    ports_view_reset(&widget->view);
    widget->known = false;
    widget->last.clear();
    widget->staged.clear();
    widget->staged_dirty = false;
    widget->refresh = false;
}

// The whole list's summary (the board draws again when it changes).
static uint64_t list_summary(const std::vector<NetDevice>* devices)
{
    uint64_t summary = 1469598103934665603ull;
    for (size_t i = 0; i < devices->size(); i++)
    {
        const NetDevice* device = &(*devices)[i];
        summary = (summary ^ device->controller) * 1099511628211ull;
        summary = (summary ^ device->device) * 1099511628211ull;
        summary = (summary ^ device->ports) * 1099511628211ull;
    }
    return summary;
}

// The staged move of `device`, or nullptr.
static const PortsStagedMove* staged_move(const PortsWidget* widget, const NetDevice* device)
{
    for (size_t i = 0; i < widget->staged.size(); i++)
    {
        const PortsStagedMove* move = &widget->staged[i];
        if (move->controller == device->controller && move->device == device->device)
        {
            return move;
        }
    }
    return nullptr;
}

// DEVICES' columns as they will be: a moved device where it's going, the
// rest where the host has them (piccolo's rebuild_staged).
static void rebuild_staged(PortsWidget* widget, const std::vector<NetDevice>* devices)
{
    widget->view.out.chips.clear();
    for (size_t i = 0; i < devices->size(); i++)
    {
        const NetDevice* device = &(*devices)[i];
        const PortsStagedMove* move = staged_move(widget, device);
        if (move != nullptr ? move->port < 0 : device->ports == 0)
        {
            widget->view.out.chips.push_back(chip_for(device));
        }
    }
    for (uint32_t p = 0; p < PORTS_WIDGET_PORTS; p++)
    {
        PortsViewColumn* column = &widget->view.ports[p];
        column->chips.clear();
        for (size_t i = 0; i < devices->size(); i++)
        {
            const NetDevice* device = &(*devices)[i];
            const PortsStagedMove* move = staged_move(widget, device);
            bool here = move != nullptr ? move->port == static_cast<int8_t>(p) : on_port(device, p);
            if (here)
            {
                column->chips.push_back(chip_for(device));
            }
        }
    }
}

// Stages `device` to `port` (-1 = on none); a move back to where the host
// has it alone is no move.
static void stage(PortsWidget* widget, const NetDevice* device, int8_t port)
{
    for (size_t i = 0; i < widget->staged.size(); i++)
    {
        if (widget->staged[i].controller == device->controller && widget->staged[i].device == device->device)
        {
            widget->staged.erase(widget->staged.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    bool already = port < 0 ? device->ports == 0 : device->ports == (1u << port);
    if (!already)
    {
        PortsStagedMove move;
        move.controller = device->controller;
        move.device = device->device;
        move.port = port;
        widget->staged.push_back(move);
    }
    widget->staged_dirty = true;
}

void ports_widget_open(PortsWidget* widget, const std::vector<NetDevice>* devices, bool pick_first)
{
    widget->open = true;
    widget->staged.clear();
    widget->staged_dirty = true;   // (the board's columns are drawn from the staged state at once)
    widget->refresh = false;
    PortsView* view = &widget->view;
    view->has_pick = false;
    if (!pick_first)
    {
        return;
    }
    for (size_t i = 0; i < devices->size() && !view->has_pick; i++)
    {
        const NetDevice* device = &(*devices)[i];
        if (on_port(device, 0) && device->kind == NetDeviceKind::gamepad)
        {
            view->picked = device->controller;
            view->has_pick = true;
        }
    }
    for (size_t i = 0; i < devices->size() && !view->has_pick; i++)
    {
        if (on_port(&(*devices)[i], 0))
        {
            view->picked = (*devices)[i].controller;
            view->has_pick = true;
        }
    }
}

void ports_widget_close(PortsWidget* widget, std::vector<PortsStagedMove>* moves)
{
    *moves = widget->staged;
    widget->staged.clear();
    widget->open = false;
    widget->refresh = true;
}

void ports_widget_update(PortsWidget* widget, const std::vector<NetDevice>* devices, bool known, const PadLink* link,
                          uint64_t now_ms)
{
    PortsView* view = &widget->view;
    view->show_out = true;   // DISABLED: the host's devices on no port (none from an older host)
    view->chip_height = CHIP_HEIGHT;
    view->port_count = PORTS_WIDGET_PORTS;
    if (!known)
    {
        if (widget->known)
        {
            ports_widget_reset(widget);
            view->port_count = PORTS_WIDGET_PORTS;
        }
        return;
    }
    if (widget->open)
    {
        // DEVICES: the columns as they'll be, again when a move is staged or
        // the host's list changes; no tabs meanwhile (the summaries stay as
        // before DEVICES: when it closes, the tabs show what changed).
        if (!widget->known)
        {
            for (uint32_t p = 0; p < PORTS_WIDGET_PORTS; p++)
            {
                widget->summary[p] = port_summary(devices, p);
            }
            widget->out_summary = out_summary(devices);
            widget->last = *devices;
            widget->known = true;
        }
        uint64_t board = list_summary(devices);
        if (widget->staged_dirty || board != widget->board_summary)
        {
            rebuild_staged(widget, devices);
            widget->board_summary = board;
            widget->staged_dirty = false;
        }
    }
    else
    {
        if (widget->refresh)
        {
            rebuild(widget, devices);   // (DEVICES closed: the host's list, not the staged one)
            widget->refresh = false;
        }
        bool changed[PORTS_VIEW_MAX_PORTS] = {};
        bool any = false;
        for (uint32_t p = 0; p < PORTS_WIDGET_PORTS; p++)
        {
            uint64_t summary = port_summary(devices, p);
            changed[p] = widget->known && summary != widget->summary[p];
            any = any || changed[p];
            widget->summary[p] = summary;
        }
        uint64_t out = out_summary(devices);
        bool out_changed = widget->known && out != widget->out_summary;
        widget->out_summary = out;
        if (!widget->known || any || out_changed)
        {
            if (widget->known)
            {
                // Who left: greyed on the port they were on.
                for (size_t i = 0; i < widget->last.size(); i++)
                {
                    const NetDevice* device = &widget->last[i];
                    uint32_t port = first_port(device);
                    if (port < PORTS_WIDGET_PORTS && !listed(devices, device))
                    {
                        PortsViewChip chip = chip_for(device);
                        chip.gone = true;
                        view->ports[port].chips.push_back(chip);
                    }
                }
            }
            rebuild(widget, devices);
            widget->last = *devices;   // (only on a change)
            if (widget->known && any)
            {
                ports_view_pop(view, changed, now_ms);
            }
            widget->known = true;
        }
    }
    // This phone's pads: this link's ping.
    for (uint32_t p = 0; p <= PORTS_WIDGET_PORTS; p++)
    {
        std::vector<PortsViewChip>* chips = p < PORTS_WIDGET_PORTS ? &view->ports[p].chips : &view->out.chips;
        for (size_t i = 0; i < chips->size(); i++)
        {
            if ((*chips)[i].has_ping)
            {
                (*chips)[i].ping_known = link->state == LinkShown::ready;
                (*chips)[i].ping_ms = link->ping_ms;
            }
        }
    }
}

// retroui's words for the ports view, in the current language (as piccolo's).
static PortsViewText view_text(const Localization* strings)
{
    PortsViewText text;
    text.tab = piccoletto_text(strings, Str::ports_tab);
    text.port = piccoletto_text(strings, Str::ports_port);
    text.ping = piccoletto_text(strings, Str::ports_ping);
    text.nobody = piccoletto_text(strings, Str::ports_nobody);
    text.off = piccoletto_text(strings, Str::ports_off);
    text.out = piccoletto_text(strings, Str::ports_out);
    text.title = piccoletto_text(strings, Str::ports_title);
    text.done = piccoletto_text(strings, Str::ports_done);
    text.move_here = piccoletto_text(strings, Str::ports_move_here);
    return text;
}

void ports_widget_draw_tabs(PortsWidget* widget, const TouchUi* ui, const Localization* strings, bool hidden, uint64_t now_ms)
{
    if (!widget->known)
    {
        return;
    }
    PortsViewText text = view_text(strings);
    ports_view_draw_tabs(&widget->view, ui->font, ui->scale, &text, false, hidden, true, now_ms);
}

NavRequest ports_widget_draw_board(PortsWidget* widget, const TouchUi* ui, const Localization* strings, uint64_t now_ms,
                                   const std::vector<NetDevice>* devices, bool known)
{
    PortsView* view = &widget->view;
    view->rows = touch_ui_height(ui) > touch_ui_width(ui);   // held upright: a row per port, as piccolo (2026-11-26)
    int32_t column = 0;
    if (view->has_pick && !ports_view_find(view, view->picked, &column))
    {
        view->has_pick = false;   // gone from the new list
    }
    PortsViewText text = view_text(strings);
    Str help = !known ? Str::ports_asking : (view->has_pick ? Str::ports_tap_new_port : Str::ports_tap_device);
    text.help = piccoletto_text(strings, help);
    PortsViewBoardInput input;
    ports_view_draw_board(view, ui->font, ui->scale, &text, now_ms, &input);
    if (input.move)
    {
        for (size_t i = 0; i < devices->size(); i++)
        {
            if ((*devices)[i].controller == input.key)
            {
                stage(widget, &(*devices)[i], static_cast<int8_t>(input.port));   // (sent when DEVICES closes)
            }
        }
        view->has_pick = false;
    }
    return input.done ? NavRequest::devices : NavRequest::none;
}
