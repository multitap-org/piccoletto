// piccoletto's own settings to and from settings/piccoletto.cfg
// (piccoletto_settings.h has the struct and its defaults).

#include "piccoletto_settings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <SDL3/SDL_locale.h>
#include <SDL3/SDL_stdinc.h>

#include "net_device_info.h"
#include "platform.h"
#include "retro_ui_theme.h"
#include "settings_file.h"
#include "shader_presets.h"

static const char* const LANGUAGE_KEYS[] = {"auto", "en", "es"};
static_assert(sizeof(LANGUAGE_KEYS) / sizeof(LANGUAGE_KEYS[0]) == static_cast<size_t>(AppLanguage::count),
              "a key for every language");
static const char* const PACING_KEYS[] = {"latency", "balanced", "smooth"};
// (piccolo's keys.)
static const char* const STATISTICS_KEYS[STATISTICS_COUNT] = {"off", "fps", "detailed", "timing"};
static const char* const STATISTICS_POSITION_KEYS[STATISTICS_POSITION_COUNT] = {"top_left", "top_right", "bottom_left", "bottom_right",
                                                                               "custom"};
static const char* const STATISTICS_X_KEYS[2] = {"remote_play_statistics_wide_x", "remote_play_statistics_upright_x"};
static const char* const STATISTICS_Y_KEYS[2] = {"remote_play_statistics_wide_y", "remote_play_statistics_upright_y"};
constexpr int32_t STATISTICS_SPOT_MOST = 1000;   // a place is in thousandths

const char* app_language_key(AppLanguage language)
{
    int32_t index = static_cast<int32_t>(language);
    return index >= 0 && index < static_cast<int32_t>(AppLanguage::count) ? LANGUAGE_KEYS[index] : "auto";
}

AppLanguage piccoletto_settings_language(const PiccolettoSettings* settings)
{
    if (settings->language != AppLanguage::automatic)
    {
        return settings->language;
    }
    // As piccolo's "auto": the first of the system's languages we have.
    int count = 0;
    SDL_Locale** locales = SDL_GetPreferredLocales(&count);
    AppLanguage language = AppLanguage::english;
    bool found = false;
    for (int i = 0; locales != nullptr && i < count && !found; i++)
    {
        const char* code = locales[i]->language;   // "es", "en", ...
        for (int32_t j = 1; code != nullptr && j < static_cast<int32_t>(AppLanguage::count); j++)
        {
            if (std::strcmp(code, LANGUAGE_KEYS[j]) == 0)
            {
                language = static_cast<AppLanguage>(j);
                found = true;
                break;
            }
        }
    }
    SDL_free(locales);
    return language;
}

// MAX OFFSCREEN's - / +, in percent (piccolo's step).
constexpr double OFFSCREEN_STEP = 0.5;

// The index of `value` in `keys`, or `fallback`.
static int32_t find_key(const char* value, const char* const* keys, int32_t count, int32_t fallback)
{
    if (value == nullptr)
    {
        return fallback;
    }
    for (int32_t i = 0; i < count; i++)
    {
        if (std::strcmp(value, keys[i]) == 0)
        {
            return i;
        }
    }
    return fallback;
}

// A picture setting's place in its list (frontends-common's picture_settings.h).
static uint32_t picture_index(const SettingsFile* file, const char* key, const char* const* keys, uint32_t count, uint32_t fallback)
{
    return static_cast<uint32_t>(
        find_key(settings_file_get(file, "", key), keys, static_cast<int32_t>(count), static_cast<int32_t>(fallback)));
}

// The bytes of `text` that fit `limit` without leaving a UTF-8 character in
// half: the first byte left out is a continuation byte when one straddles.
static size_t utf8_fit(const char* text, size_t limit)
{
    size_t length = std::strlen(text);
    if (length <= limit)
    {
        return length;
    }
    size_t cut = limit;
    while (cut > 0 && (static_cast<uint8_t>(text[cut]) & 0xC0u) == 0x80u)
    {
        cut--;
    }
    return cut;
}

void piccoletto_settings_set_name(PiccolettoSettings* settings, const char* name)
{
    size_t bytes = utf8_fit(name, sizeof(settings->phone_name) - 1);
    std::memcpy(settings->phone_name, name, bytes);
    settings->phone_name[bytes] = '\0';
}

void piccoletto_settings_set_user_name(PiccolettoSettings* settings, const char* name)
{
    size_t bytes = net_device_name_fit(name, NET_DEVICE_NAME_TYPED_MAX);
    std::memcpy(settings->user_name, name, bytes);
    settings->user_name[bytes] = '\0';
}

void piccoletto_settings_default_name(char* out, size_t size)
{
    // As piccolo's (frontends-common): "<HOST NAME>" from this device's name
    // when it can be found (Android: the activity passes the device's name,
    // else the model); in the browser the browser's name the same way
    // ("FIREFOX"); else MY PHONE.
    char browser[32];
    if (net_device_default_name_here(out, size))
    {
        return;
    }
    if (platform_browser_name(browser, sizeof(browser)))
    {
        net_device_default_name(browser, out, size);
        if (out[0] != '\0')
        {
            return;
        }
    }
    std::snprintf(out, size, "%s", PiccolettoSettings{}.phone_name);
}

bool piccoletto_settings_first_start_shown(const PiccolettoSettings* settings, bool opened_with_link, bool settings_unreadable)
{
    return !settings->first_start_done && !opened_with_link && !settings_unreadable;
}

// `key`, or a file from before's `old_key`.
static const char* get_either(const SettingsFile* file, const char* key, const char* old_key)
{
    const char* value = settings_file_get(file, "", key);
    return value != nullptr ? value : settings_file_get(file, "", old_key);
}

// The old OVERLAY OPACITY's default, percent (before the four opacities).
constexpr int32_t OLD_OPACITY_DEFAULT = 60;

// A percent 0..100 at `key`, if there and valid.
static void read_percent(const SettingsFile* file, const char* key, int32_t* out, int32_t minimum = 0, int32_t maximum = 100)
{
    const char* text = settings_file_get(file, "", key);
    if (text == nullptr)
    {
        return;
    }
    char* end = nullptr;
    long value = std::strtol(text, &end, 10);
    if (end != text && value >= minimum && value <= maximum)
    {
        *out = static_cast<int32_t>(value);
    }
}

static void write_percent(SettingsFile* file, const char* key, int32_t value)
{
    char text[16];
    std::snprintf(text, sizeof(text), "%d", static_cast<int>(value));
    settings_file_set(file, "", key, text);
}

static const char* shader_key(bool gl)
{
    return gl ? "remote_play_shader_gl" : "remote_play_shader";
}

static int32_t clamp_spot(long value)
{
    value = value < 0 ? 0 : value;
    return value > STATISTICS_SPOT_MOST ? STATISTICS_SPOT_MOST : static_cast<int32_t>(value);
}

// CUSTOM's place in the file (none, or not a number: 0).
static int32_t read_spot(const char* text)
{
    return clamp_spot(text != nullptr ? std::strtol(text, nullptr, 10) : 0);
}

void piccoletto_settings_load(PiccolettoSettings* settings, const SettingsFile* file)
{
    bool gl = settings->shader_gl;
    *settings = PiccolettoSettings{};
    settings->shader_gl = gl;
    const char* name = settings_file_get(file, "", "phone_name");
    if (name != nullptr && name[0] != '\0')
    {
        piccoletto_settings_set_name(settings, name);
    }
    else
    {
        char first[PHONE_NAME_SIZE];
        piccoletto_settings_default_name(first, sizeof(first));
        piccoletto_settings_set_name(settings, first);
    }
    const char* user = settings_file_get(file, "", "user_name");
    piccoletto_settings_set_user_name(settings, user != nullptr ? user : "");
    // FIRST START: done, not done yet (a new install, or one opened only by
    // links so far), or a file from before it (it always has a phone_name):
    // an existing install, which never sees it.
    const char* first_start = settings_file_get(file, "", "first_start_done");
    settings->first_start_done = first_start != nullptr ? std::strcmp(first_start, "true") == 0 : name != nullptr;
    // piccolo's keys (Andrés, 2026-11-30: l7); a file from before has the old
    // ones, read once (the next save writes the new ones and drops those).
    settings->theme = RetroUiTheme::blue;
    retro_ui_theme_from_key(get_either(file, "ui_theme", "theme"), &settings->theme);   // (unknown: BLUE)
    const char* hd_font = settings_file_get(file, "", "ui_hd_font");
    settings->hd_font_set = hd_font != nullptr;
    settings->hd_font = hd_font != nullptr && std::strcmp(hd_font, "true") == 0;
    settings->language = static_cast<AppLanguage>(
        find_key(settings_file_get(file, "", "language"), LANGUAGE_KEYS, static_cast<int32_t>(AppLanguage::count), 0));
    const char* vibrate = get_either(file, "touch_pad_vibrate", "vibrate");
    settings->vibrate = vibrate == nullptr || std::strcmp(vibrate, "false") != 0;
    read_percent(file, "touch_pad_opacity", &settings->pad_fill);
    read_percent(file, "touch_pad_border_opacity", &settings->pad_border);
    read_percent(file, "touch_pad_label_opacity", &settings->pad_labels);
    read_percent(file, "touch_pad_background_opacity", &settings->pad_background);
    const char* smooth = settings_file_get(file, "", "touch_pad_smooth");
    settings->pad_smooth = smooth != nullptr && std::strcmp(smooth, "true") == 0;
    read_percent(file, "touch_buttons_fill", &settings->buttons_fill);
    read_percent(file, "touch_buttons_border", &settings->buttons_border);
    read_percent(file, "touch_buttons_labels", &settings->buttons_labels);
    read_percent(file, "touch_buttons_size", &settings->buttons_size, 50, 200);
    read_percent(file, "touch_buttons_rounding", &settings->buttons_rounding);
    const char* folded = settings_file_get(file, "", "touch_squares_folded");
    settings->squares_folded = folded != nullptr && std::strcmp(folded, "true") == 0;
    const char* look_set = settings_file_get(file, "", "touch_pad_look_set");
    const char* old_opacity = settings_file_get(file, "", "overlay_opacity");   // before 2026-11-30: 0..1
    if (look_set != nullptr)
    {
        settings->pad_look_set = std::strcmp(look_set, "true") == 0;
    }
    else
    {
        // A file from before the four (piccoletto's one OVERLAY OPACITY, 10..100,
        // always saved): a value the user changed keeps working as FILL and
        // wins; the old default (60) was no choice, so the theme's levels follow.
        int32_t old = OLD_OPACITY_DEFAULT;
        if (settings_file_get(file, "", "touch_pad_opacity") != nullptr)
        {
            read_percent(file, "touch_pad_opacity", &old);
        }
        else if (old_opacity != nullptr)
        {
            float value = std::strtof(old_opacity, nullptr);
            if (std::isfinite(value) && value >= 0.0f && value <= 1.0f)
            {
                old = static_cast<int32_t>(std::lround(value * 100.0f));
            }
        }
        settings->pad_look_set = old != OLD_OPACITY_DEFAULT;
        settings->pad_fill = settings->pad_look_set ? old : PiccolettoSettings{}.pad_fill;
    }
    const char* beacon = settings_file_get(file, "", "net_beacon");
    if (beacon != nullptr)
    {
        std::snprintf(settings->beacon, sizeof(settings->beacon), "%s", beacon);
    }
    // (Before 2026-12-18: remote_play_stats, the panel with both sides' numbers.)
    const char* old_stats = settings_file_get(file, "", "remote_play_stats");
    bool panel = old_stats != nullptr && std::strcmp(old_stats, "true") == 0;
    piccoletto_settings_set_statistics(
        settings, static_cast<uint32_t>(find_key(settings_file_get(file, "", "remote_play_statistics"), STATISTICS_KEYS,
                                                 static_cast<int32_t>(STATISTICS_COUNT),
                                                 static_cast<int32_t>(panel ? STATISTICS_TIMING : STATISTICS_OFF))));
    if (settings->statistics == STATISTICS_OFF)
    {
        uint32_t level = static_cast<uint32_t>(find_key(settings_file_get(file, "", "remote_play_statistics_shown"), STATISTICS_KEYS,
                                                        static_cast<int32_t>(STATISTICS_COUNT), static_cast<int32_t>(STATISTICS_DETAILED)));
        settings->statistics_shown = level != STATISTICS_OFF ? level : STATISTICS_DETAILED;
    }
    settings->statistics_position = static_cast<uint32_t>(
        find_key(settings_file_get(file, "", "remote_play_statistics_position"), STATISTICS_POSITION_KEYS,
                 static_cast<int32_t>(STATISTICS_POSITION_COUNT), 0));
    for (uint32_t way = 0; way < 2; way++)
    {
        settings->statistics_x[way] = read_spot(settings_file_get(file, "", STATISTICS_X_KEYS[way]));
        settings->statistics_y[way] = read_spot(settings_file_get(file, "", STATISTICS_Y_KEYS[way]));
    }
    settings->pacing = static_cast<StreamPacing>(
        find_key(settings_file_get(file, "", "remote_play_pacing"), PACING_KEYS, static_cast<int32_t>(StreamPacing::count), 1));
    // One key per GPU path: a device that changes path keeps the other's choice.
    const char* shader = settings_file_get(file, "", shader_key(settings->shader_gl));
    settings->shader = shader != nullptr ? shader_preset_find(settings->shader_gl, shader) : 0;
    // The picture: piccolo's values (frontends-common's picture_settings.h).
    settings->scaling = picture_index(file, "remote_play_scaling", PICTURE_SCALING_KEYS, PICTURE_SCALING_COUNT,
                                      PICTURE_SCALING_DEFAULT);
    const char* offscreen = settings_file_get(file, "", "remote_play_max_offscreen");
    settings->max_offscreen = offscreen != nullptr ? piccoletto_settings_step_offscreen(std::strtod(offscreen, nullptr), 0)
                                                   : PICTURE_MAX_OFFSCREEN_DEFAULT;
    settings->filter = picture_index(file, "remote_play_filter", PICTURE_FILTER_KEYS, PICTURE_FILTER_COUNT, PICTURE_FILTER_DEFAULT);
    settings->color_profile = picture_index(file, "remote_play_color_profile", PICTURE_COLOR_PROFILE_KEYS,
                                            PICTURE_COLOR_PROFILE_COUNT, PICTURE_COLOR_PROFILE_NONE);
}

void piccoletto_settings_save(const PiccolettoSettings* settings, SettingsFile* file)
{
    settings_file_set(file, "", "phone_name", settings->phone_name);
    settings_file_set(file, "", "user_name", settings->user_name);
    settings_file_set(file, "", "ui_theme", retro_ui_theme_key(settings->theme));
    if (settings->hd_font_set)
    {
        settings_file_set(file, "", "ui_hd_font", settings->hd_font ? "true" : "false");
    }
    settings_file_set(file, "", "first_start_done", settings->first_start_done ? "true" : "false");
    settings_file_set(file, "", "language", LANGUAGE_KEYS[static_cast<int32_t>(settings->language)]);
    settings_file_set(file, "", "touch_pad_vibrate", settings->vibrate ? "true" : "false");
    write_percent(file, "touch_pad_opacity", settings->pad_fill);
    write_percent(file, "touch_pad_border_opacity", settings->pad_border);
    write_percent(file, "touch_pad_label_opacity", settings->pad_labels);
    write_percent(file, "touch_pad_background_opacity", settings->pad_background);
    settings_file_set(file, "", "touch_pad_smooth", settings->pad_smooth ? "true" : "false");
    settings_file_set(file, "", "touch_pad_look_set", settings->pad_look_set ? "true" : "false");
    write_percent(file, "touch_buttons_fill", settings->buttons_fill);
    write_percent(file, "touch_buttons_border", settings->buttons_border);
    write_percent(file, "touch_buttons_labels", settings->buttons_labels);
    write_percent(file, "touch_buttons_size", settings->buttons_size);
    write_percent(file, "touch_buttons_rounding", settings->buttons_rounding);
    settings_file_set(file, "", "touch_squares_folded", settings->squares_folded ? "true" : "false");
    settings_file_set(file, "", "net_beacon", settings->beacon);
    const char* const OLD_KEYS[] = {"theme", "vibrate", "overlay_opacity",   // (before 2026-11-30)
                                    "remote_play_stats", "remote_play_hud_portrait_x", "remote_play_hud_portrait_y",
                                    "remote_play_hud_landscape_x", "remote_play_hud_landscape_y"};   // (before 2026-12-18)
    for (size_t i = 0; i < sizeof(OLD_KEYS) / sizeof(OLD_KEYS[0]); i++)
    {
        settings_file_remove(file, "", OLD_KEYS[i]);
    }
    settings_file_set(file, "", "remote_play_pacing", PACING_KEYS[static_cast<int32_t>(settings->pacing)]);
    settings_file_set(file, "", "remote_play_statistics", STATISTICS_KEYS[settings->statistics < STATISTICS_COUNT ? settings->statistics : 0]);
    settings_file_set(file, "", "remote_play_statistics_shown",
                      STATISTICS_KEYS[settings->statistics_shown < STATISTICS_COUNT ? settings->statistics_shown : 0]);
    settings_file_set(file, "", "remote_play_statistics_position",
                      STATISTICS_POSITION_KEYS[settings->statistics_position < STATISTICS_POSITION_COUNT ? settings->statistics_position : 0]);
    for (uint32_t way = 0; way < 2; way++)
    {
        char spot[16];
        std::snprintf(spot, sizeof(spot), "%d", static_cast<int>(settings->statistics_x[way]));
        settings_file_set(file, "", STATISTICS_X_KEYS[way], spot);
        std::snprintf(spot, sizeof(spot), "%d", static_cast<int>(settings->statistics_y[way]));
        settings_file_set(file, "", STATISTICS_Y_KEYS[way], spot);
    }
    settings_file_set(file, "", shader_key(settings->shader_gl), shader_preset(settings->shader_gl, settings->shader)->key);
    settings_file_set(file, "", "remote_play_scaling", PICTURE_SCALING_KEYS[settings->scaling < PICTURE_SCALING_COUNT ? settings->scaling : 0]);
    char offscreen[16];
    std::snprintf(offscreen, sizeof(offscreen), "%g", settings->max_offscreen);
    settings_file_set(file, "", "remote_play_max_offscreen", offscreen);
    settings_file_set(file, "", "remote_play_filter",
                      PICTURE_FILTER_KEYS[settings->filter < PICTURE_FILTER_COUNT ? settings->filter : PICTURE_FILTER_DEFAULT]);
    settings_file_set(file, "", "remote_play_color_profile",
                      PICTURE_COLOR_PROFILE_KEYS[settings->color_profile < PICTURE_COLOR_PROFILE_COUNT ? settings->color_profile : 0]);
}

StreamPacingPlan stream_pacing_plan(StreamPacing pacing, uint32_t usual_in_flight)
{
    StreamPacingPlan plan;
    plan.queue = pacing == StreamPacing::smooth ? 3 : 1;
    plan.in_flight = pacing == StreamPacing::latency ? 1 : usual_in_flight;
    plan.start_late = pacing == StreamPacing::latency;
    plan.host_delay = pacing == StreamPacing::smooth;
    return plan;
}

void piccoletto_settings_set_statistics(PiccolettoSettings* settings, uint32_t statistics)
{
    settings->statistics = statistics < STATISTICS_COUNT ? statistics : STATISTICS_OFF;
    if (settings->statistics != STATISTICS_OFF)
    {
        settings->statistics_shown = settings->statistics;
    }
}

double piccoletto_settings_step_offscreen(double percent, int32_t steps)
{
    // On the steps (a value from a file may be between two), then moved.
    double value = std::round(percent / OFFSCREEN_STEP) * OFFSCREEN_STEP;
    value += static_cast<double>(steps) * OFFSCREEN_STEP;
    if (!(value >= PICTURE_MAX_OFFSCREEN_MIN))   // (NaN too)
    {
        return PICTURE_MAX_OFFSCREEN_MIN;
    }
    return value > PICTURE_MAX_OFFSCREEN_MAX ? PICTURE_MAX_OFFSCREEN_MAX : value;
}

void piccoletto_settings_toggle_statistics(PiccolettoSettings* settings)
{
    piccoletto_settings_set_statistics(settings, settings->statistics == STATISTICS_OFF ? settings->statistics_shown : STATISTICS_OFF);
}

void piccoletto_settings_set_statistics_spot(PiccolettoSettings* settings, bool upright, float x, float y)
{
    uint32_t way = upright ? 1u : 0u;
    uint32_t position = settings->statistics_position;   // the corners' order: top left, top right, bottom left, bottom right
    if (position != STATISTICS_POSITION_CUSTOM)
    {
        settings->statistics_x[1 - way] = position % 2 == 1 ? STATISTICS_SPOT_MOST : 0;
        settings->statistics_y[1 - way] = position >= 2 ? STATISTICS_SPOT_MOST : 0;
    }
    settings->statistics_x[way] = clamp_spot(std::lround(x * static_cast<float>(STATISTICS_SPOT_MOST)));
    settings->statistics_y[way] = clamp_spot(std::lround(y * static_cast<float>(STATISTICS_SPOT_MOST)));
    settings->statistics_position = STATISTICS_POSITION_CUSTOM;
}
