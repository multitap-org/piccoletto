// piccoletto's settings rules that need no GUI: a phone's name cut between
// UTF-8 characters, the default name a phone starts with, the old keys read
// once, the pacing's plan.
//
//   piccoletto_settings_test

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "piccoletto_settings.h"
#include "net_device_info.h"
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

    // The default name and the host name are the libraries' now (their own
    // tests: frontends-common's frontend_net_device_info for the cut, the
    // capitals and the first label, hosts-common's host_name_test for the
    // machine's name). What stays piccoletto's: its suffix, and a file that
    // never named the phone starts with this machine's name or MY PHONE.
    char name[32];
    net_device_default_name("kitchen", NetAppKind::piccoletto, name, sizeof(name));
    check(std::strcmp(name, "KITCHEN (piccoletto)") == 0, "default: host name, capitals, piccoletto's suffix");
    {
        char here[PHONE_NAME_SIZE];
        bool found = net_device_default_name_here(NetAppKind::piccoletto, here, sizeof(here));
        PiccolettoSettings unnamed;
        SettingsFile empty;
        piccoletto_settings_load(&unnamed, &empty);
        check(std::strcmp(unnamed.phone_name, found ? here : "MY PHONE") == 0, "default: this machine's name, else MY PHONE");
    }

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
