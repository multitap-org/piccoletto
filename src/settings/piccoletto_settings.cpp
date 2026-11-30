// piccoletto's own settings to and from settings/piccoletto.cfg
// (piccoletto_settings.h has the struct and its defaults).

#include "piccoletto_settings.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "retro_ui_theme.h"
#include "settings_file.h"
#include "shader_presets.h"

// In RetroUiTheme's order; the console themes are named after the hardware
// their colors come from.
static const char* const THEME_NAMES[] = {"BLUE",         "PURPLE",        "ZSNES",         "BLACK",
                                          "8-BIT GRAY",   "8-BIT RED",     "16-BIT GRAY A", "16-BIT GRAY B"};
static_assert(sizeof(THEME_NAMES) / sizeof(THEME_NAMES[0]) == static_cast<size_t>(RetroUiTheme::count),
              "a name for every theme");
static const char* const LANGUAGE_KEYS[] = {"en", "es"};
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
        std::snprintf(settings->phone_name, sizeof(settings->phone_name), "%s", name);
    }
    settings->theme = RetroUiTheme::blue;
    retro_ui_theme_from_key(settings_file_get(file, "", "theme"), &settings->theme);   // (unknown: BLUE)
    settings->language = static_cast<AppLanguage>(
        find_key(settings_file_get(file, "", "language"), LANGUAGE_KEYS, static_cast<int32_t>(AppLanguage::count), 0));
    const char* vibrate = settings_file_get(file, "", "vibrate");
    settings->vibrate = vibrate == nullptr || std::strcmp(vibrate, "false") != 0;
    const char* opacity = settings_file_get(file, "", "overlay_opacity");
    if (opacity != nullptr)
    {
        float value = std::strtof(opacity, nullptr);
        if (std::isfinite(value) && value >= 0.1f && value <= 1.0f)
        {
            settings->overlay_opacity = value;
        }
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
    settings_file_set(file, "", "theme", retro_ui_theme_key(settings->theme));
    settings_file_set(file, "", "language", LANGUAGE_KEYS[static_cast<int32_t>(settings->language)]);
    settings_file_set(file, "", "vibrate", settings->vibrate ? "true" : "false");
    char value[16];
    std::snprintf(value, sizeof(value), "%.2f", static_cast<double>(settings->overlay_opacity));
    settings_file_set(file, "", "overlay_opacity", value);
    settings_file_set(file, "", "remote_play_pacing", PACING_KEYS[static_cast<int32_t>(settings->pacing)]);
    settings_file_set(file, "", shader_key(settings->shader_gl), shader_preset(settings->shader_gl, settings->shader)->key);
}
