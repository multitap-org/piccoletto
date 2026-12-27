// This phone's pad and the port it plays on, and DEVICES (who plays on the
// host's ports, moving one).

#include "host_ports.h"

// --- The pad ----------------------------------------------------------------

// A guest that only watches has no pad there, nor a pointer.
static bool may_play(const Hosts* hosts)
{
    return hosts->ok && hosts->link.status == LinkStatus::ready &&
           (hosts->link.linked != HOSTS_GUEST || hosts->guest.level == NetGuestLevel::play);
}

static uint32_t send_pad_locked(Hosts* hosts, const RetroPad* pad)
{
    if (!may_play(hosts))
    {
        return 0;
    }
    NetRetroPadState state;
    state.buttons = pad->buttons;
    for (int32_t stick = 0; stick < 2; stick++)
    {
        state.analog[stick][0] = pad->analog[stick][0];
        state.analog[stick][1] = pad->analog[stick][1];
    }
    uint8_t packet[NET_INPUT_MAX_PACKET];
    size_t size = net_input_push_retropad(&hosts->ports.pad_sender, 0, &state, packet, sizeof(packet));
    uint32_t number = size > 0 ? hosts->ports.pad_sender.history[0].frame : 0;
    if (size > 0)
    {
        net_client_send(&hosts->net.client, NetChannel::input, packet, size);
        if (!hosts->ports.pad_sent)
        {
            // Where the pad plays is asked again behind it: the answer is
            // the first report sent once the host had the pad (a guest's
            // port comes by itself: the next one counts).
            hosts->ports.pad_sent = true;
            if (hosts->link.linked != HOSTS_GUEST)
            {
                hosts->ports.pad_request = hosts->next_request;
                host_ports_request_controllers(hosts);
            }
        }
    }
    return number;
}

uint32_t hosts_send_pad(Hosts* hosts, const RetroPad* pad)
{
    net_client_service_lock(&hosts->net);
    uint32_t number = send_pad_locked(hosts, pad);
    net_client_service_unlock(&hosts->net);
    return number;
}

constexpr uint32_t POINTER_REST_FRAMES = 30;   // half a second: lost packets don't leave it held

void hosts_send_pointer(Hosts* hosts, const NetPointerState* state)
{
    net_client_service_lock(&hosts->net);
    uint32_t* rest = &hosts->ports.pointer_rest;
    if (may_play(hosts) && (state->on || *rest > 0))
    {
        *rest = state->on ? POINTER_REST_FRAMES : *rest - 1;
        uint8_t packet[NET_INPUT_MAX_PACKET];
        size_t size = net_input_push_pointer(&hosts->ports.pointer_sender, state, packet, sizeof(packet));
        if (size > 0)
        {
            net_client_send(&hosts->net.client, NetChannel::input, packet, size);
        }
    }
    net_client_service_unlock(&hosts->net);
}

int32_t hosts_pad_port(const Hosts* hosts)
{
    return hosts->link.status == LinkStatus::ready && hosts->ports.pad_port >= 0 ? hosts->ports.pad_port + 1 : 0;
}

bool hosts_pad_join_due(const Hosts* hosts, double now)
{
    const HostsPorts* ports = &hosts->ports;
    return hosts->link.status == LinkStatus::ready && ports->controllers_known && ports->pad_port < 0 &&
           ports->report_fresh_at >= 0.0 && now - ports->report_fresh_at >= HOSTS_JOIN_SETTLE_SECONDS;
}

// --- DEVICES ----------------------------------------------------------------

// The host's devices list (under the lock): devices_request with SETTINGS
// granted (DEVICES moves them), devices_watch without (the ports' tabs, read only).
void host_ports_request(Hosts* hosts)
{
    if (!hosts->ports.devices_wanted || hosts->link.status != LinkStatus::ready || hosts->link.linked < 0 ||
        hosts->link.linked >= static_cast<int32_t>(hosts->known.list.size()))
    {
        return;   // a guest has no DEVICES
    }
    bool full = (hosts->known.list[static_cast<size_t>(hosts->link.linked)].granted & NET_CAP_SETTINGS) != 0;
    uint8_t message[16];
    size_t size = full ? net_settings_write_devices_request(message, sizeof(message), hosts->next_request++)
                       : net_settings_write_devices_watch(message, sizeof(message), hosts->next_request++);
    if (size > 0)
    {
        net_client_send(&hosts->net.client, NetChannel::control, message, size);
    }
}

void hosts_request_devices(Hosts* hosts)
{
    hosts->ports.devices_wanted = true;
    if (hosts->ok)
    {
        net_client_service_lock(&hosts->net);
        host_ports_request(hosts);
        net_client_service_unlock(&hosts->net);
    }
}

void hosts_move_device(Hosts* hosts, const NetDevice* device, int8_t port)
{
    if (!hosts->ok || hosts->link.status != LinkStatus::ready)
    {
        return;
    }
    uint8_t message[16];
    size_t size = net_settings_write_device_port(message, sizeof(message), device->controller, device->device, port);
    if (size > 0)
    {
        net_client_service_lock(&hosts->net);
        net_client_send(&hosts->net.client, NetChannel::control, message, size);
        net_client_service_unlock(&hosts->net);
        SDL_Log("Network: %s to port %d", device->name.c_str(), port + 1);
    }
}

// --- The host's messages, and the connection coming and going ---------------

// Its devices list and where our pads play: true when the message was one
// of them.
bool host_ports_message(Hosts* hosts, const NetClientEvent* event)
{
    // DEVICES: who plays on the host's ports (asked for, then sent whenever it changes).
    if (event->size > 0 && event->data[0] == static_cast<uint8_t>(NetSettingsMessage::devices))
    {
        uint32_t id = 0;
        if (net_settings_read_devices(event->data, event->size, &id, &hosts->ports.devices))
        {
            hosts->ports.devices_known = true;
        }
        return true;
    }
    // Where our pads play (asked when connected, pushed when it changes).
    if (event->size > 0 && event->data[0] == static_cast<uint8_t>(NetSettingsMessage::controllers))
    {
        uint32_t id = 0;
        NetControllers controllers;
        if (net_settings_read_controllers(event->data, event->size, &id, &controllers))
        {
            if (controllers.pad_ports[0] != hosts->ports.pad_port)
            {
                SDL_Log("Network: this phone's pad is on port %d", controllers.pad_ports[0] + 1);
            }
            hosts->ports.pad_port = controllers.pad_ports[0];
            hosts->ports.controllers_known = true;
            if (hosts->ports.pad_request != 0 && id == hosts->ports.pad_request)
            {
                hosts->ports.report_fresh = true;   // the answer to the request sent behind our first pad
            }
        }
        return true;
    }
    return false;
}

// A connection is ready (hosts_forget_state emptied what the last one said):
// DEVICES, if it is open, is asked for again.
void host_ports_link_ready(Hosts* hosts)
{
    host_ports_request(hosts);
}

// Once a loop (under the lock): when the first report sent once the host had
// our pad came (hosts_pad_join_due waits a little after it).
void host_ports_update(Hosts* hosts, double now)
{
    if (hosts->ports.report_fresh && hosts->ports.report_fresh_at < 0.0)
    {
        hosts->ports.report_fresh_at = now;
    }
}

// Where our pads play there: asked once connected, and again behind the
// first pad packet (a guest's port comes by itself).
void host_ports_request_controllers(Hosts* hosts)
{
    uint8_t request[16];
    size_t size = net_settings_write_controllers_request(request, sizeof(request), hosts->next_request++);
    net_client_send(&hosts->net.client, NetChannel::control, request, size);
}

// The connection closed, or SETTINGS was taken away: the list goes.
void host_ports_forget_devices(Hosts* hosts)
{
    hosts->ports.devices_known = false;
    hosts->ports.devices.clear();
}
