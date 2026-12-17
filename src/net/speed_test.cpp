// The speed test with the connected host (down, then up) and HOME's refresh,
// which connects, measures and leaves.

#include "speed_test.h"

#include "host_link.h"
#include "known_hosts.h"

// --- The test's steps -------------------------------------------------------

// The host being measured, found by its key; nullptr once it left the list.
static KnownHost* speed_host(Hosts* hosts)
{
    for (size_t i = 0; i < hosts->known.list.size(); i++)
    {
        if (std::memcmp(hosts->known.list[i].key, hosts->speed.key, NET_KEY_SIZE) == 0)
        {
            return &hosts->known.list[i];
        }
    }
    return nullptr;
}

// The test is over. Completed (every step, down and up): its speeds are the
// host's, saved. Not (the connection went, a report never came): no data,
// 0 as never measured (Andrés: "y si no se pudo completar NaN"), so HOME
// shows no speed rather than a half or an old one as fresh; hosts.cfg keeps
// the last completed test. `counts`: it counts as this run's test for the
// host (not run again on its own at the next connection).
static void speed_end(Hosts* hosts, bool complete, bool counts)
{
    HostsSpeedTest* speed = &hosts->speed;
    bool was_running = speed->running;
    speed->running = false;
    speed->waiting = false;
    hosts->net.speed.active = false;
    speed->sender.active = false;
    KnownHost* host = was_running ? speed_host(hosts) : nullptr;
    if (host == nullptr)
    {
        return;
    }
    host->measured = host->measured || counts;
    // A direction that got nothing through (its first rate lost too much,
    // or its report never came) leaves the test half done: no data either,
    // never "0.0 MBPS" beside the other direction's speed.
    if (complete && (speed->down_kbps == 0 || speed->up_kbps == 0))
    {
        SDL_Log("Network: the speed test to %s measured only one direction (%.1f down, %.1f up)", host->name.c_str(),
                speed->down_kbps / 1000.0, speed->up_kbps / 1000.0);
        complete = false;
    }
    if (complete)
    {
        host->down_kbps = speed->down_kbps;
        host->up_kbps = speed->up_kbps;
        SDL_Log("Network: speed to %s: %.1f Mbit/s down, %.1f up", host->name.c_str(), host->down_kbps / 1000.0,
                host->up_kbps / 1000.0);
        known_hosts_write_info(hosts, host);
        return;
    }
    host->down_kbps = 0;
    host->up_kbps = 0;
    SDL_Log("Network: the speed test to %s didn't complete: no data", host->name.c_str());
}

// The connection is going (left, closed): a test running ends without data.
void speed_test_stop(Hosts* hosts)
{
    speed_end(hosts, false, false);
}

static void speed_finish(Hosts* hosts, bool complete)
{
    speed_end(hosts, complete, true);
    if (hosts->measure_only)
    {
        // Connected only to measure (HOME's refresh): done, leave.
        hosts->measure_only = false;
        hosts_disconnect(hosts);
    }
}

// The next rate, or the next direction, or done.
static void speed_next(Hosts* hosts)
{
    HostsSpeedTest* speed = &hosts->speed;
    if (speed->step >= SPEED_RATE_COUNT)
    {
        if (speed->direction == NetSpeedDirection::up)
        {
            speed_finish(hosts, true);
            return;
        }
        speed->direction = NetSpeedDirection::up;
        speed->step = 0;
    }
    uint32_t id = speed->next_id++;
    uint32_t rate = SPEED_RATES_KBPS[speed->step];
    uint8_t out[32];
    size_t size = net_speed_write_request(out, sizeof(out), id, speed->direction, rate, SPEED_TEST_MS);
    if (!net_client_send(&hosts->net.client, NetChannel::control, out, size))
    {
        speed_finish(hosts, false);
        return;
    }
    if (speed->direction == NetSpeedDirection::down)
    {
        net_speed_receiver_start(&hosts->net.speed, id, 0, 0.0);
    }
    else
    {
        net_speed_sender_start(&speed->sender, id, 0, rate, SPEED_TEST_MS, net_seconds());
    }
    speed->waiting = true;
    speed->asked_at = net_seconds();
}

void speed_test_start(Hosts* hosts)
{
    hosts->speed = HostsSpeedTest{};
    if (hosts->link.linked < 0 || hosts->link.linked >= static_cast<int32_t>(hosts->known.list.size()))
    {
        return;
    }
    hosts->speed.running = true;
    std::memcpy(hosts->speed.key, hosts->known.list[static_cast<size_t>(hosts->link.linked)].key, NET_KEY_SIZE);
    speed_next(hosts);
}

// A report: what got through at this rate; the next rate, or the next
// direction once the loss is too high.
void speed_test_report(Hosts* hosts, const NetSpeedReport* report)
{
    HostsSpeedTest* speed = &hosts->speed;
    if (!speed->running || !speed->waiting || report->direction != speed->direction)
    {
        return;
    }
    double sent = 0.0;
    double received = 0.0;
    double bytes = 0.0;
    double seconds = 0.0;
    if (report->direction == NetSpeedDirection::down)
    {
        if (report->id != hosts->net.speed.id)
        {
            return;
        }
        NetSpeedReport ours;
        net_speed_receiver_report(&hosts->net.speed, NetSpeedDirection::down, &ours);
        sent = report->packets;
        received = ours.packets;
        bytes = static_cast<double>(ours.bytes);
        seconds = report->seconds;
        hosts->net.speed.active = false;
    }
    else
    {
        if (report->id != speed->sender.id)
        {
            return;
        }
        sent = speed->sender.sent;
        received = report->packets;
        bytes = static_cast<double>(report->bytes);
        seconds = speed->sender.duration;
    }
    double loss = sent > 0.0 ? 1.0 - received / sent : 1.0;
    loss = loss < 0.0 ? 0.0 : loss;
    uint32_t kbps = seconds > 0.0 ? static_cast<uint32_t>(bytes * 8.0 / seconds / 1000.0) : 0;
    SDL_Log("Network: speed %s asked %.0f Mbit/s, got %.1f, loss %.1f%% (%u of %u packets)",
            report->direction == NetSpeedDirection::down ? "down" : "up", SPEED_RATES_KBPS[speed->step] / 1000.0,
            kbps / 1000.0, loss * 100.0, static_cast<unsigned>(received), static_cast<unsigned>(sent));
    // The host shows it too (piccolo's SETTINGS > NETWORK): what we made of
    // this step, as net_probe --speedtest sends it.
    NetSpeedResult result;
    result.direction = report->direction;
    result.asked_kbps = SPEED_RATES_KBPS[speed->step];
    result.got_kbps = kbps;
    result.loss_per_mille = static_cast<uint16_t>(loss * 1000.0 + 0.5);
    uint8_t out[32];
    net_client_send(&hosts->net.client, NetChannel::control, out, net_speed_write_result(out, sizeof(out), &result));
    if (loss <= SPEED_MAX_LOSS)
    {
        uint32_t* best = report->direction == NetSpeedDirection::down ? &speed->down_kbps : &speed->up_kbps;
        *best = kbps > *best ? kbps : *best;
    }
    speed->waiting = false;
    speed->step = loss > SPEED_MAX_LOSS ? SPEED_RATE_COUNT : speed->step + 1;
    speed_next(hosts);
}

// Once a frame while a test runs: our packets going up, a report that never comes.
void speed_test_update(Hosts* hosts)
{
    HostsSpeedTest* speed = &hosts->speed;
    if (!speed->running)
    {
        return;
    }
    if (speed->sender.active)
    {
        uint8_t packet[NET_SPEED_PACKET_SIZE];
        uint32_t due = net_speed_sender_due(&speed->sender, net_seconds());
        for (uint32_t i = 0; i < due; i++)
        {
            size_t size = net_speed_write_data(packet, sizeof(packet), speed->sender.id, speed->sender.sent);
            net_client_send(&hosts->net.client, NetChannel::input, packet, size);
            net_speed_sender_sent(&speed->sender, size);
        }
    }
    // A report that never comes: the host is busy with another test, or the
    // report was lost on the way. (The test's data no longer goes through the
    // event queue, frontends-common 0cba829, so the flood can't push the
    // report out of it.) That direction ends there, as at a loss over 2%,
    // and the test goes on: the rates that did get through are data. (A host
    // that answers nothing ends with nothing measured: no data, not saved.)
    if (speed->waiting && net_seconds() - speed->asked_at > SPEED_REPORT_WAIT_SECONDS)
    {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Network: no speed report from the host at %.0f Mbit/s %s; that direction ends",
                    SPEED_RATES_KBPS[speed->step] / 1000.0, speed->direction == NetSpeedDirection::down ? "down" : "up");
        speed->waiting = false;
        hosts->net.speed.active = false;
        speed->sender.active = false;
        speed->step = SPEED_RATE_COUNT;
        speed_next(hosts);
    }
}

// --- HOME's refresh ---------------------------------------------------------

static bool measure_locked(Hosts* hosts, int32_t index)
{
    if (!hosts->ok || index < 0 || index >= static_cast<int32_t>(hosts->known.list.size()))
    {
        return false;
    }
    if (hosts->link.status == LinkStatus::ready && hosts->link.linked == index)
    {
        if (!hosts->speed.running)
        {
            speed_test_start(hosts);
        }
        return true;
    }
    if (hosts->link.status == LinkStatus::connecting || hosts->link.status == LinkStatus::ready ||
        net_client_unpairing(&hosts->net.client))
    {
        return false;
    }
    if (!host_link_connect_locked(hosts, index))
    {
        return false;
    }
    hosts->measure_wanted = true;
    hosts->measure_only = true;
    return true;
}

bool hosts_measure(Hosts* hosts, int32_t index)
{
    net_client_service_lock(&hosts->net);
    bool started = measure_locked(hosts, index);
    net_client_service_unlock(&hosts->net);
    return started;
}

bool hosts_measuring(const Hosts* hosts, int32_t index)
{
    if (hosts->link.linked != index)
    {
        return false;
    }
    return hosts->speed.running || (hosts->link.status == LinkStatus::connecting && hosts->measure_wanted);
}

// --- The host's messages -----------------------------------------------------

// The host's report: true when the message was one. (The test's packets on
// the input channel never come here: the connection's thread counts them.)
bool speed_test_message(Hosts* hosts, const NetClientEvent* event)
{
    if (event->channel == NetChannel::input)
    {
        return true;
    }
    NetSpeedReport report;
    if (event->size > 0 && event->data[0] == NET_SPEED_REPORT && net_speed_read_report(event->data, event->size, &report))
    {
        speed_test_report(hosts, &report);
        return true;
    }
    return false;
}
