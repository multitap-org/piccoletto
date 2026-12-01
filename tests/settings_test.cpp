// piccoletto's settings rules that need no GUI: a phone's name cut between
// UTF-8 characters, and the default name made from the machine's host name.
//
//   piccoletto_settings_test

#include <cstdio>
#include <cstring>

#include "piccoletto_settings.h"
#include "platform.h"

static int g_failures = 0;

static void check(bool ok, const char* what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", what);
        g_failures++;
    }
}

int main()
{
    PiccolettoSettings settings;

    // 31 bytes fit; a two-byte character straddling the end goes whole.
    piccoletto_settings_set_name(&settings, "SHORT");
    check(std::strcmp(settings.phone_name, "SHORT") == 0, "name: a short one is kept");
    piccoletto_settings_set_name(&settings, "0123456789012345678901234567890");   // 31
    check(std::strlen(settings.phone_name) == 31, "name: 31 bytes fit");
    piccoletto_settings_set_name(&settings, "012345678901234567890123456789\xC3\x91");   // 30 + N-tilde: 32 bytes
    check(std::strcmp(settings.phone_name, "012345678901234567890123456789") == 0, "name: a character straddling the end is dropped whole");
    piccoletto_settings_set_name(&settings, "01234567890123456789012345678\xE2\x82\xAC");   // 29 + euro sign (3): 32 bytes
    check(std::strcmp(settings.phone_name, "01234567890123456789012345678") == 0, "name: a three-byte one too");
    piccoletto_settings_set_name(&settings, "0123456789012345678901234567\xE2\x82\xAC");   // 28 + 3 = 31: fits
    check(std::strlen(settings.phone_name) == 31, "name: a multibyte one that fits stays");

    char name[PHONE_NAME_SIZE];
    piccoletto_default_name("kitchen", name, sizeof(name));
    check(std::strcmp(name, "KITCHEN (piccoletto)") == 0, "default: host name, capitals, suffix");
    piccoletto_default_name("desktop.local", name, sizeof(name));
    check(std::strcmp(name, "DESKTOP (piccoletto)") == 0, "default: only the first label");
    piccoletto_default_name("a-very-long-machine-name-indeed", name, sizeof(name));
    check(std::strlen(name) <= 31 && std::strcmp(name + std::strlen(name) - 13, " (piccoletto)") == 0 &&
              std::strncmp(name, "A-VERY-LONG-MACHINE", 18) == 0,
          "default: a long host name is cut, the suffix stays");
    piccoletto_default_name("01234567890123456\xC3\xB1x", name, sizeof(name));   // 17 + 2-byte char ends at 19 > 18
    check(std::strcmp(name, "01234567890123456 (piccoletto)") == 0, "default: cut between characters too");
    piccoletto_default_name("", name, sizeof(name));
    check(name[0] == '\0', "default: no host name, no name");
    piccoletto_default_name(".local", name, sizeof(name));
    check(name[0] == '\0', "default: nothing before the dot, no name");

    // The platform's (Linux here): some name, and it fits what was asked.
    char host[64];
    bool found = platform_host_name(host, sizeof(host));
    check(found == (host[0] != '\0') && std::strlen(host) < sizeof(host), "platform: a host name or nothing, within the buffer");
    char tiny[4];
    platform_host_name(tiny, sizeof(tiny));
    check(std::strlen(tiny) <= 3, "platform: a small buffer is ended");

    // The pacing: LATENCY is one frame in flight and a late start, SMOOTH a
    // queue of three and the host's own delay, BALANCED neither.
    StreamPacingPlan latency = stream_pacing_plan(StreamPacing::latency, 2);
    check(latency.queue == 1 && latency.in_flight == 1 && latency.start_late && !latency.host_delay, "pacing: latency");
    StreamPacingPlan balanced = stream_pacing_plan(StreamPacing::balanced, 2);
    check(balanced.queue == 1 && balanced.in_flight == 2 && !balanced.start_late && !balanced.host_delay, "pacing: balanced");
    StreamPacingPlan smooth = stream_pacing_plan(StreamPacing::smooth, 2);
    check(smooth.queue == 3 && smooth.in_flight == 2 && !smooth.start_late && smooth.host_delay, "pacing: smooth");

    std::printf("%s\n", g_failures == 0 ? "settings: all passed" : "settings: FAILED");
    return g_failures == 0 ? 0 : 1;
}
