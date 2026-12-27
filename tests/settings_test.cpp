// piccoletto's settings rules that need no GUI: a phone's name cut between
// UTF-8 characters, the default name a phone starts with, the old keys read
// once, FIRST START's once-only rule, HD FONT, the picture's keys, the pacing's plan.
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

    piccoletto_settings_set_user_name(&settings, "0123456789012345678901234567890\xC3\x91xyz");
    check(std::strcmp(settings.user_name, "0123456789012345678901234567890\xC3\x91") == 0, "nickname: 32 characters");
    piccoletto_settings_set_user_name(&settings, "");
    check(settings.user_name[0] == '\0', "nickname: none");

    // The default name and the host name are the libraries' now (their own
    // tests: frontends-common's frontend_net_device_info for the cut, the
    // capitals and the first label, hosts-common's host_name_test for the
    // machine's name). What stays piccoletto's: a file that never named the
    // phone starts with this machine's name or MY PHONE.
    char name[32];
    net_device_default_name("kitchen", name, sizeof(name));
    check(std::strcmp(name, "KITCHEN") == 0, "default: host name, capitals, no app suffix");
    {
        char here[PHONE_NAME_SIZE];
        bool found = net_device_default_name_here(here, sizeof(here));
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
                  old_settings.pad_fill == 30 && old_settings.pad_look_set && old_settings.language == AppLanguage::spanish,
              "old keys: read (a changed OVERLAY OPACITY is FILL OPACITY, set)");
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
        check(fresh.pad_fill == 20 && fresh.pad_border == 50 && fresh.pad_labels == 70 && fresh.pad_background == 100 &&
                  !fresh.pad_look_set,
              "defaults: piccolo's four opacities, following the theme");
    }

    // The four opacities (piccolo's keys) and touch_pad_look_set go round
    // trip; a file from before the four keeps a changed opacity as FILL, and
    // its old default (60, always saved) follows the theme.
    {
        PiccolettoSettings set;
        set.pad_fill = 35;
        set.pad_border = 0;
        set.pad_labels = 100;
        set.pad_background = 55;
        set.pad_look_set = true;
        set.pad_smooth = true;
        set.buttons_size = 150;
        set.buttons_rounding = 100;
        set.squares_folded = true;
        SettingsFile file;
        piccoletto_settings_save(&set, &file);
        const char* border = settings_file_get(&file, "", "touch_pad_border_opacity");
        const char* labels = settings_file_get(&file, "", "touch_pad_label_opacity");
        const char* background = settings_file_get(&file, "", "touch_pad_background_opacity");
        const char* look_set = settings_file_get(&file, "", "touch_pad_look_set");
        check(border != nullptr && std::strcmp(border, "0") == 0 && labels != nullptr && std::strcmp(labels, "100") == 0 &&
                  background != nullptr && std::strcmp(background, "55") == 0 && look_set != nullptr &&
                  std::strcmp(look_set, "true") == 0,
              "opacities: saved under piccolo's keys");
        PiccolettoSettings read;
        piccoletto_settings_load(&read, &file);
        check(read.pad_fill == 35 && read.pad_border == 0 && read.pad_labels == 100 && read.pad_background == 55 && read.pad_look_set,
              "opacities: read back");
        check(read.pad_smooth, "SMOOTH: read back");
        check(read.buttons_size == 150 && read.buttons_rounding == 100 && read.squares_folded, "the squares' look: read back");

        SettingsFile before;
        settings_file_set(&before, "", "touch_pad_opacity", "60");
        PiccolettoSettings untouched;
        piccoletto_settings_load(&untouched, &before);
        check(!untouched.pad_look_set && untouched.pad_fill == 20, "opacities: the old default follows the theme");
        settings_file_set(&before, "", "touch_pad_opacity", "40");
        PiccolettoSettings changed;
        piccoletto_settings_load(&changed, &before);
        check(changed.pad_look_set && changed.pad_fill == 40, "opacities: a changed old value keeps working as FILL");
        settings_file_set(&before, "", "touch_pad_opacity", "150");
        PiccolettoSettings bad;
        piccoletto_settings_load(&bad, &before);
        check(bad.pad_fill == 20 && !bad.pad_look_set, "opacities: out of 0..100 is ignored");
    }

    // STATISTICS: its level and corner, the level the HUD square brings back,
    // and the panel from before it.
    {
        PiccolettoSettings set;
        check(set.statistics == STATISTICS_OFF, "statistics: off at first");
        piccoletto_settings_toggle_statistics(&set);
        check(set.statistics == STATISTICS_DETAILED, "statistics: the square brings DETAILED the first time");
        piccoletto_settings_set_statistics(&set, STATISTICS_TIMING);
        piccoletto_settings_toggle_statistics(&set);
        check(set.statistics == STATISTICS_OFF, "statistics: the square hides it");
        set.statistics_position = 3;
        SettingsFile file;
        settings_file_set(&file, "", "remote_play_hud_portrait_x", "250");
        piccoletto_settings_save(&set, &file);
        check(settings_file_get(&file, "", "remote_play_hud_portrait_x") == nullptr, "statistics: the dragged places are gone");
        PiccolettoSettings read;
        piccoletto_settings_load(&read, &file);
        check(read.statistics == STATISTICS_OFF && read.statistics_position == 3, "statistics: read back");
        piccoletto_settings_toggle_statistics(&read);
        check(read.statistics == STATISTICS_TIMING, "statistics: the last level again, after a restart too");
        // Dragged from BOTTOM RIGHT on a wide screen: CUSTOM there, the corner still when upright.
        piccoletto_settings_set_statistics_spot(&read, false, 0.25f, 0.5f);
        check(read.statistics_position == STATISTICS_POSITION_CUSTOM && read.statistics_x[0] == 250 && read.statistics_y[0] == 500,
              "statistics: dragged, CUSTOM");
        check(read.statistics_x[1] == 1000 && read.statistics_y[1] == 1000, "statistics: the other way up keeps the corner");
        piccoletto_settings_set_statistics_spot(&read, true, 2.0f, -1.0f);
        check(read.statistics_x[0] == 250 && read.statistics_x[1] == 1000 && read.statistics_y[1] == 0,
              "statistics: each way up its own place, inside the screen");
        SettingsFile dragged_file;
        piccoletto_settings_save(&read, &dragged_file);
        PiccolettoSettings dragged;
        piccoletto_settings_load(&dragged, &dragged_file);
        check(dragged.statistics_position == STATISTICS_POSITION_CUSTOM && dragged.statistics_x[0] == 250 && dragged.statistics_y[0] == 500 &&
                  dragged.statistics_x[1] == 1000 && dragged.statistics_y[1] == 0,
              "statistics: CUSTOM read back");
        SettingsFile old;
        settings_file_set(&old, "", "remote_play_stats", "true");
        PiccolettoSettings upgraded;
        piccoletto_settings_load(&upgraded, &old);
        check(upgraded.statistics == STATISTICS_TIMING, "statistics: the old panel is TIMING");
    }

    // FIRST START: shown once, while piccoletto.cfg has no first_start_done.
    // A new install (no file) sees it; an install from before it (a file
    // with a phone_name: every save writes one) never does; a start from a
    // link skips it and leaves it for the next plain start, even after the
    // link's run saved the file.
    {
        SettingsFile none;
        PiccolettoSettings fresh;
        piccoletto_settings_load(&fresh, &none);
        check(!fresh.first_start_done, "first start: a new install hasn't done it");
        check(piccoletto_settings_first_start_shown(&fresh, false, false), "first start: shown at a plain start");
        check(!piccoletto_settings_first_start_shown(&fresh, true, false), "first start: not when opened with a link");
        check(!piccoletto_settings_first_start_shown(&fresh, false, true), "first start: not over an unreadable piccoletto.cfg");

        SettingsFile linked;
        piccoletto_settings_save(&fresh, &linked);   // the link's run saves
        const char* saved = settings_file_get(&linked, "", "first_start_done");
        check(saved != nullptr && std::strcmp(saved, "false") == 0, "first start: saved as not done yet");
        PiccolettoSettings later;
        piccoletto_settings_load(&later, &linked);
        check(piccoletto_settings_first_start_shown(&later, false, false), "first start: still waits for the next plain start");

        SettingsFile existing;
        settings_file_set(&existing, "", "phone_name", "ANA'S PHONE");
        settings_file_set(&existing, "", "ui_theme", "zsnes");
        PiccolettoSettings old;
        piccoletto_settings_load(&old, &existing);
        check(old.first_start_done && !piccoletto_settings_first_start_shown(&old, false, false),
              "first start: an existing install never sees it");

        later.first_start_done = true;   // START
        SettingsFile done;
        piccoletto_settings_save(&later, &done);
        PiccolettoSettings after;
        piccoletto_settings_load(&after, &done);
        check(after.first_start_done && !piccoletto_settings_first_start_shown(&after, false, false), "first start: once only");
    }

    // HD FONT (piccolo's ui_hd_font): a file without it follows the theme
    // and doesn't get one; set by hand, it goes round trip.
    {
        SettingsFile before;
        settings_file_set(&before, "", "ui_theme", "dolphin_white");
        PiccolettoSettings follows;
        piccoletto_settings_load(&follows, &before);
        check(!follows.hd_font_set, "hd font: a file without it follows the theme");
        SettingsFile saved;
        piccoletto_settings_save(&follows, &saved);
        check(settings_file_get(&saved, "", "ui_hd_font") == nullptr, "hd font: not written while it follows");
        follows.hd_font = false;
        follows.hd_font_set = true;
        piccoletto_settings_save(&follows, &saved);
        PiccolettoSettings off;
        piccoletto_settings_load(&off, &saved);
        check(off.hd_font_set && !off.hd_font, "hd font: OFF by hand kept");
    }

    // REMOTE PLAY's picture: piccolo's defaults without the keys, and its
    // values (frontends-common's picture_settings.h) saved and read back.
    {
        SettingsFile file;
        PiccolettoSettings picture;
        piccoletto_settings_load(&picture, &file);
        check(picture.scaling == PICTURE_SCALING_DEFAULT && picture.max_offscreen == PICTURE_MAX_OFFSCREEN_DEFAULT &&
                  picture.filter == PICTURE_FILTER_DEFAULT && picture.color_profile == PICTURE_COLOR_PROFILE_NONE,
              "picture: piccolo's defaults (FULL, 5%, SHARP BILINEAR, NONE)");
        picture.scaling = 3;
        picture.max_offscreen = 12.5;
        picture.filter = 0;
        picture.color_profile = 1;
        piccoletto_settings_save(&picture, &file);
        const char* scaling = settings_file_get(&file, "", "remote_play_scaling");
        const char* profile = settings_file_get(&file, "", "remote_play_color_profile");
        check(scaling != nullptr && std::strcmp(scaling, "auto") == 0 && profile != nullptr && std::strcmp(profile, "gba") == 0,
              "picture: saved with piccolo's values");
        PiccolettoSettings back;
        piccoletto_settings_load(&back, &file);
        check(back.scaling == 3 && back.max_offscreen == 12.5 && back.filter == 0 && back.color_profile == 1, "picture: read back");
        settings_file_set(&file, "", "remote_play_scaling", "sideways");
        settings_file_set(&file, "", "remote_play_max_offscreen", "80");
        settings_file_set(&file, "", "remote_play_color_profile", "commodore");
        piccoletto_settings_load(&back, &file);
        check(back.scaling == PICTURE_SCALING_DEFAULT && back.max_offscreen == PICTURE_MAX_OFFSCREEN_MAX &&
                  back.color_profile == PICTURE_COLOR_PROFILE_NONE,
              "picture: unknown values are the defaults, the percent kept in range");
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
