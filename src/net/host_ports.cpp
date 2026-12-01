// This phone's pad and the port it plays on, and DEVICES (who plays on the
// host's ports, moving one).

#include "host_ports.h"

// --- The pad ----------------------------------------------------------------

static void send_pad_locked(Hosts* hosts, const RetroPad* pad)
{
    if (!hosts->ok || hosts->link.status != LinkStatus::ready ||
        (hosts->link.linked == HOSTS_GUEST && hosts->guest.level != NetGuestLevel::play))
    {
        return;   // a guest that only watches has no pad there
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
    if (size > 0)
    {
        net_client_send(&hosts->net.client, NetChannel::input, packet, size);
    }
}

void hosts_send_pad(Hosts* hosts, const RetroPad* pad)
{
    net_client_service_lock(&hosts->net);
    send_pad_locked(hosts, pad);
    net_client_service_unlock(&hosts->net);
}

int32_t hosts_pad_port(const Hosts* hosts)
{
    return hosts->link.status == LinkStatus::ready && hosts->ports.pad_port >= 0 ? hosts->ports.pad_port + 1 : 0;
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
