// piccoletto's own settings to and from settings/piccoletto.cfg
// (piccoletto_settings.h has the struct and its defaults).

#include "piccoletto_settings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "platform.h"
#include "retro_ui_theme.h"
#include "settings_file.h"
#include "shader_presets.h"

// In RetroUiTheme's order; the console themes are named after the hardware
// their colors come from.
static const char* const THEME_NAMES[] = {"BLUE",         "ATOMIC PURPLE",        "ZSNES",         "BLACK",
                                          "8-BIT GRAY",   "8-BIT RED",     "16-BIT GRAY A", "16-BIT GRAY B"};
static_assert(sizeof(THEME_NAMES) / sizeof(THEME_NAMES[0]) == static_cast<size_t>(RetroUiTheme::count),
              "a name for every theme");
static const char* const LANGUAGE_KEYS[] = {"auto", "en", "es"};
static const char* const PACING_KEYS[] = {"latency", "balanced", "smooth"};

const char* app_theme_name(RetroUiTheme theme)
{
    int32_t index = static_cast<int32_t>(theme);
    return index >= 0 && index < static_cast<int32_t>(RetroUiTheme::count) ? THEME_NAMES[index] : "?";
}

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

void piccoletto_default_name(const char* host_name, char* out, size_t capacity)
{
    static const char SUFFIX[] = " (piccoletto)";
    out[0] = '\0';
    size_t suffix = sizeof(SUFFIX) - 1;
    size_t host = 0;
    while (host_name[host] != '\0' && host_name[host] != '.')
    {
        host++;   // (the first label: "kitchen.local" is KITCHEN)
    }
    if (host == 0 || capacity <= suffix + 1)
    {
        return;
    }
    char label[PHONE_NAME_SIZE] = {};
    std::snprintf(label, sizeof(label), "%.*s", static_cast<int>(host), host_name);
    size_t kept = utf8_fit(label, capacity - 1 - suffix);
    for (size_t i = 0; i < kept; i++)
    {
        if (label[i] >= 'a' && label[i] <= 'z')
        {
            label[i] = static_cast<char>(label[i] - 'a' + 'A');
        }
    }
    std::snprintf(out, capacity, "%.*s%s", static_cast<int>(kept), label, SUFFIX);
}

// `key`, or a file from before's `old_key`.
static const char* get_either(const SettingsFile* file, const char* key, const char* old_key)
{
    const char* value = settings_file_get(file, "", key);
    return value != nullptr ? value : settings_file_get(file, "", old_key);
}

static const char* shader_key(bool gl)
{
    return gl ? "remote_play_shader_gl" : "remote_play_shader";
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
        // Never named: this machine's name, when it can be found (else MY PHONE).
        char host_name[PHONE_NAME_SIZE * 4];
        char first[PHONE_NAME_SIZE];
        if (platform_host_name(host_name, sizeof(host_name)))
        {
            piccoletto_default_name(host_name, first, sizeof(first));
            if (first[0] != '\0')
            {
                piccoletto_settings_set_name(settings, first);
            }
        }
    }
    // piccolo's keys (Andrés, 2026-11-30: l7); a file from before has the old
    // ones, read once (the next save writes the new ones and drops those).
    settings->theme = RetroUiTheme::blue;
    retro_ui_theme_from_key(get_either(file, "ui_theme", "theme"), &settings->theme);   // (unknown: BLUE)
    settings->language = static_cast<AppLanguage>(
        find_key(settings_file_get(file, "", "language"), LANGUAGE_KEYS, static_cast<int32_t>(AppLanguage::count), 0));
    const char* vibrate = get_either(file, "touch_pad_vibrate", "vibrate");
    settings->vibrate = vibrate == nullptr || std::strcmp(vibrate, "false") != 0;
    const char* percent = settings_file_get(file, "", "touch_pad_opacity");   // a percent, as piccolo's
    const char* opacity = settings_file_get(file, "", "overlay_opacity");     // before: 0..1
    float value = percent != nullptr ? std::strtof(percent, nullptr) / 100.0f
                  : (opacity != nullptr ? std::strtof(opacity, nullptr) : settings->overlay_opacity);
    if (std::isfinite(value) && value >= 0.1f && value <= 1.0f)
    {
        settings->overlay_opacity = value;
    }
    const char* beacon = settings_file_get(file, "", "net_beacon");
    if (beacon != nullptr)
    {
        std::snprintf(settings->beacon, sizeof(settings->beacon), "%s", beacon);
    }
    settings->pacing = static_cast<StreamPacing>(
        find_key(settings_file_get(file, "", "remote_play_pacing"), PACING_KEYS, static_cast<int32_t>(StreamPacing::count), 1));
    // One key per GPU path: a device that changes path keeps the other's choice.
    const char* shader = settings_file_get(file, "", shader_key(settings->shader_gl));
    settings->shader = shader != nullptr ? shader_preset_find(settings->shader_gl, shader) : 0;
}

void piccoletto_settings_save(const PiccolettoSettings* settings, SettingsFile* file)
{
    settings_file_set(file, "", "phone_name", settings->phone_name);
    settings_file_set(file, "", "ui_theme", retro_ui_theme_key(settings->theme));
    settings_file_set(file, "", "language", LANGUAGE_KEYS[static_cast<int32_t>(settings->language)]);
    settings_file_set(file, "", "touch_pad_vibrate", settings->vibrate ? "true" : "false");
    char value[16];
    std::snprintf(value, sizeof(value), "%d", static_cast<int>(std::lround(settings->overlay_opacity * 100.0f)));
    settings_file_set(file, "", "touch_pad_opacity", value);
    settings_file_set(file, "", "net_beacon", settings->beacon);
    const char* const OLD_KEYS[] = {"theme", "vibrate", "overlay_opacity"};   // (before 2026-11-30)
    for (size_t i = 0; i < sizeof(OLD_KEYS) / sizeof(OLD_KEYS[0]); i++)
    {
        settings_file_remove(file, "", OLD_KEYS[i]);
    }
    settings_file_set(file, "", "remote_play_pacing", PACING_KEYS[static_cast<int32_t>(settings->pacing)]);
    settings_file_set(file, "", shader_key(settings->shader_gl), shader_preset(settings->shader_gl, settings->shader)->key);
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
