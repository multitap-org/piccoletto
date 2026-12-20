// REMOTE PLAY's measured latency (stream_latency.h): pad states against the
// pictures that answer them, the middle of the last second and the graph.

#include "stream_latency.h"

#include <cmath>
#include <cstdio>

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::printf("FAIL: %s\n", what);
        g_failures++;
    }
}

constexpr uint64_t MS = 1000000u;

int main()
{
    StreamLatency latency;
    check(stream_latency_middle(&latency, 5000 * MS) == 0.0f, "nothing measured: 0");

    // A pad state each 16 ms, its picture 48 ms later; one hiccup of 130 ms.
    uint64_t now = 0;
    for (uint32_t n = 1; n <= 60; n++)
    {
        uint64_t read = 10000 * MS + n * 16 * MS;
        stream_latency_sent(&latency, n, read);
        now = read + (n == 30 ? 130 : 48) * MS;
        stream_latency_shown(&latency, n, now);
    }
    check(latency.count == 60 && std::fabs(stream_latency_middle(&latency, now) - 48.0f) < 0.01f, "the middle one, not the hiccup");

    float columns[STREAM_LATENCY_COLUMNS];
    stream_latency_columns(&latency, now, columns);
    float highest = 0.0f;
    uint32_t filled = 0;
    for (float column : columns)
    {
        highest = column > highest ? column : highest;
        filled += column > 0.0f ? 1 : 0;
    }
    check(std::fabs(highest - 130.0f) < 0.01f && columns[STREAM_LATENCY_COLUMNS - 1] > 0.0f, "the graph has the hiccup, the newest at the right");
    check(filled >= STREAM_LATENCY_COLUMNS - 5, "and no holes between pictures");

    // What can't be measured isn't.
    stream_latency_shown(&latency, 60, now + 16 * MS);
    stream_latency_shown(&latency, 0, now + 16 * MS);
    stream_latency_shown(&latency, 999, now + 16 * MS);
    check(latency.count == 60, "a repeated state, none told, or one never sent: no sample");

    stream_latency_columns(&latency, now + 2000 * MS, columns);
    check(stream_latency_middle(&latency, now + 2000 * MS) == 0.0f && columns[0] == 0.0f && columns[STREAM_LATENCY_COLUMNS - 1] == 0.0f,
          "older than a second: gone");

    std::printf("%s\n", g_failures == 0 ? "stream latency: all passed" : "stream latency: FAILED");
    return g_failures == 0 ? 0 : 1;
}
