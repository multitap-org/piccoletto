// piccoletto's settings rules that need no GUI: a phone's name cut between
// UTF-8 characters, the default name made from the machine's host name, the
// old keys read once, the pacing's plan.
//
//   piccoletto_settings_test

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "piccoletto_settings.h"
#include "platform.h"
#include "retro_ui_theme.h"
#include "settings_file.h"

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

    // 63 bytes fit (piccolo's limit, NET_DEVICE_NAME_MAX); a character
    // straddling the end goes whole.
    std::string sixty(60, '0');
    piccoletto_settings_set_name(&settings, "SHORT");
    check(std::strcmp(settings.phone_name, "SHORT") == 0, "name: a short one is kept");
    piccoletto_settings_set_name(&settings, (sixty + "123").c_str());   // 63
    check(std::strlen(settings.phone_name) == 63, "name: 63 bytes fit");
    piccoletto_settings_set_name(&settings, (sixty + "12\xC3\x91").c_str());   // 62 + N-tilde: 64 bytes
    check(sixty + "12" == settings.phone_name, "name: a character straddling the end is dropped whole");
    piccoletto_settings_set_name(&settings, (sixty + "1\xE2\x82\xAC").c_str());   // 61 + euro sign (3): 64 bytes
    check(sixty + "1" == settings.phone_name, "name: a three-byte one too");
    piccoletto_settings_set_name(&settings, (sixty + "\xE2\x82\xAC").c_str());   // 60 + 3 = 63: fits
    check(std::strlen(settings.phone_name) == 63, "name: a multibyte one that fits stays");

    char name[32];   // (a small field: where the cut falls)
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

    // A piccoletto.cfg from before has the old keys: read once, saved as piccolo's (l7).
    {
        SettingsFile old_file;
        settings_file_set(&old_file, "", "theme", "zsnes");
        settings_file_set(&old_file, "", "vibrate", "false");
        settings_file_set(&old_file, "", "overlay_opacity", "0.30");
        settings_file_set(&old_file, "", "language", "es");
        PiccolettoSettings old_settings;
        piccoletto_settings_load(&old_settings, &old_file);
        check(old_settings.theme == RetroUiTheme::zsnes && !old_settings.vibrate &&
                  std::fabs(old_settings.overlay_opacity - 0.3f) < 0.001f && old_settings.language == AppLanguage::spanish,
              "old keys: read");
        piccoletto_settings_save(&old_settings, &old_file);
        const char* theme = settings_file_get(&old_file, "", "ui_theme");
        const char* opacity = settings_file_get(&old_file, "", "touch_pad_opacity");
        check(theme != nullptr && std::strcmp(theme, "zsnes") == 0 && opacity != nullptr && std::strcmp(opacity, "30") == 0 &&
                  settings_file_get(&old_file, "", "touch_pad_vibrate") != nullptr,
              "old keys: saved as piccolo's (opacity a percent)");
        check(settings_file_get(&old_file, "", "theme") == nullptr && settings_file_get(&old_file, "", "vibrate") == nullptr &&
                  settings_file_get(&old_file, "", "overlay_opacity") == nullptr,
              "old keys: gone after the save");
        PiccolettoSettings fresh;
        SettingsFile empty;
        piccoletto_settings_load(&fresh, &empty);
        check(fresh.language == AppLanguage::automatic && fresh.beacon[0] == '\0', "defaults: language AUTO, the default beacon");
    }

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
