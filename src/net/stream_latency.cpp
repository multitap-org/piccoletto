// REMOTE PLAY's whole latency, measured (stream_latency.h).

#include "stream_latency.h"

#include <algorithm>

constexpr uint64_t SECOND_NS = 1000000000u;
constexpr uint64_t GAP_NS = 100000000u;   // no picture for longer: a hole in the graph, not a wide bar

void stream_latency_sent(StreamLatency* latency, uint32_t number, uint64_t read_ns)
{
    if (number != 0)
    {
        latency->sent_number[number % STREAM_LATENCY_KEPT] = number;
        latency->sent_ns[number % STREAM_LATENCY_KEPT] = read_ns;
    }
}

void stream_latency_shown(StreamLatency* latency, uint32_t input, uint64_t now_ns)
{
    uint32_t slot = input % STREAM_LATENCY_KEPT;
    if (input == 0 || input == latency->last_input || latency->sent_number[slot] != input || now_ns < latency->sent_ns[slot])
    {
        return;
    }
    latency->last_input = input;
    latency->shown_ns[latency->next] = now_ns;
    latency->ms[latency->next] = static_cast<float>(now_ns - latency->sent_ns[slot]) / 1.0e6f;
    latency->next = (latency->next + 1) % STREAM_LATENCY_KEPT;
    latency->count += latency->count < STREAM_LATENCY_KEPT ? 1 : 0;
}

// The sample `back` ones ago (0: the newest) when it's of the last second; false: no more.
static bool sample(const StreamLatency* latency, uint32_t back, uint64_t now_ns, uint32_t* index)
{
    if (back >= latency->count)
    {
        return false;
    }
    *index = (latency->next + STREAM_LATENCY_KEPT - 1 - back) % STREAM_LATENCY_KEPT;
    return latency->shown_ns[*index] <= now_ns && now_ns - latency->shown_ns[*index] < SECOND_NS;
}

float stream_latency_middle(const StreamLatency* latency, uint64_t now_ns)
{
    float sorted[STREAM_LATENCY_KEPT];
    uint32_t count = 0;
    uint32_t index = 0;
    while (sample(latency, count, now_ns, &index))
    {
        sorted[count++] = latency->ms[index];
    }
    if (count == 0)
    {
        return 0.0f;
    }
    std::nth_element(sorted, sorted + count / 2, sorted + count);
    return sorted[count / 2];
}

void stream_latency_columns(const StreamLatency* latency, uint64_t now_ns, float columns[STREAM_LATENCY_COLUMNS])
{
    std::fill(columns, columns + STREAM_LATENCY_COLUMNS, 0.0f);
    uint64_t after_ns = now_ns;   // the picture after this one: this one was on screen until then
    uint32_t index = 0;
    for (uint32_t back = 0; sample(latency, back, now_ns, &index); back++)
    {
        uint64_t shown_ns = latency->shown_ns[index];
        uint64_t until_ns = after_ns - shown_ns > GAP_NS ? shown_ns : after_ns;
        uint64_t from = (now_ns - until_ns) * STREAM_LATENCY_COLUMNS / SECOND_NS;
        uint64_t to = (now_ns - shown_ns) * STREAM_LATENCY_COLUMNS / SECOND_NS;
        for (uint64_t column = from; column <= to && column < STREAM_LATENCY_COLUMNS; column++)
        {
            float* shown = &columns[STREAM_LATENCY_COLUMNS - 1 - column];
            *shown = std::max(*shown, latency->ms[index]);
        }
        after_ns = shown_ns;
    }
}
