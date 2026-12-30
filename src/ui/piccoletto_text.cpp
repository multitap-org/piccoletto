// piccoletto's UI text in the current language (piccoletto_text.h).

#include "piccoletto_text.h"

#include "piccoletto_settings.h"

#include <cstdio>
#include <string>

#include <SDL3/SDL.h>

#include "host_fs.h"
#include "picture_settings.h"
#include "shader_presets.h"

// In RetroUiTheme's order; the console themes are named after the hardware
// their colors come from.
static const Str THEME_NAMES[] = {Str::theme_blue,          Str::theme_purple,        Str::theme_zsnes,
                                  Str::theme_black,         Str::theme_gray8,         Str::theme_red8,
                                  Str::theme_gray16a,       Str::theme_gray16b,       Str::theme_xenon_white,
                                  Str::theme_acid_black,    Str::theme_dolphin_white, Str::theme_dolphin_black,
                                  Str::theme_gray32,        Str::theme_monolith_black, Str::theme_black_hd,
                                  Str::theme_spice};
static_assert(sizeof(THEME_NAMES) / sizeof(THEME_NAMES[0]) == static_cast<size_t>(RetroUiTheme::count),
              "a name for every theme");

bool piccoletto_text_init(Localization* strings)
{
    return localization_init(strings, piccoletto_strings_table(), static_cast<uint32_t>(Str::count));
}

const char* piccoletto_text(const Localization* strings, Str id)
{
    return id == Str::count ? "" : localization_get(strings, static_cast<uint32_t>(id));
}

void piccoletto_text_load_language(Localization* strings, AppLanguage language, const char* root)
{
    if (language != AppLanguage::spanish)
    {
        localization_use_english(strings);
        return;
    }
    const char* code = app_language_key(language);
    std::string file = std::string("lang/") + code + ".po";
    std::string user_copy = root[0] == '\0' ? std::string() : std::string(root) + "/" + file;
    const char* base = SDL_GetBasePath();   // ends with a separator; SDL owns it
    std::string bundled = base != nullptr ? std::string(base) + file : file;
    host_fs_forward_slashes(bundled.data());
    const std::string* path = !user_copy.empty() && host_fs_exists(user_copy.c_str()) ? &user_copy : &bundled;
    localization_load_po(strings, path->c_str(), code);
}

const char* piccoletto_shader_label(const Localization* strings, bool gl, int32_t index)
{
    if (index == 0)
    {
        return piccoletto_text(strings, Str::shader_none);
    }
    return shader_preset(gl, index)->label;
}

// The words in the order of frontends-common's keys (picture_settings.h).
static const Str SCALING_NAMES[] = {Str::scaling_full, Str::scaling_integer_under, Str::scaling_integer_over, Str::scaling_auto};
static_assert(sizeof(SCALING_NAMES) / sizeof(SCALING_NAMES[0]) == PICTURE_SCALING_COUNT, "a name for every scaling");
static const Str FILTER_NAMES[] = {Str::filter_nearest, Str::filter_bilinear, Str::filter_sharp_bilinear};
static_assert(sizeof(FILTER_NAMES) / sizeof(FILTER_NAMES[0]) == PICTURE_FILTER_COUNT, "a name for every filter");
static const Str COLOR_PROFILE_NAMES[] = {
    Str::color_profile_none,     Str::color_profile_gba,         Str::color_profile_gba_sp101, Str::color_profile_gba_nso,
    Str::color_profile_gbc,      Str::color_profile_gbc_gambatte, Str::color_profile_gb_micro, Str::color_profile_nds,
    Str::color_profile_nds_lite, Str::color_profile_psp,         Str::color_profile_switch_oled, Str::color_profile_palm,
    Str::color_profile_vba,      Str::color_profile_ntsc,
};
static_assert(sizeof(COLOR_PROFILE_NAMES) / sizeof(COLOR_PROFILE_NAMES[0]) == PICTURE_COLOR_PROFILE_COUNT,
              "a name for every color profile");

static const Str STATISTICS_NAMES[STATISTICS_COUNT] = {Str::value_off, Str::statistics_fps, Str::statistics_detailed,
                                                       Str::statistics_timing};
static const Str STATISTICS_POSITION_NAMES[STATISTICS_POSITION_COUNT] = {Str::position_top_left, Str::position_top_right,
                                                                         Str::position_bottom_left, Str::position_bottom_right,
                                                                         Str::position_custom};

const char* piccoletto_statistics_label(const Localization* strings, uint32_t index)
{
    return index < STATISTICS_COUNT ? piccoletto_text(strings, STATISTICS_NAMES[index]) : "?";
}

const char* piccoletto_statistics_position_label(const Localization* strings, uint32_t index)
{
    return index < STATISTICS_POSITION_COUNT ? piccoletto_text(strings, STATISTICS_POSITION_NAMES[index]) : "?";
}

const char* piccoletto_scaling_label(const Localization* strings, uint32_t index)
{
    return index < PICTURE_SCALING_COUNT ? piccoletto_text(strings, SCALING_NAMES[index]) : "?";
}

const char* piccoletto_filter_label(const Localization* strings, uint32_t index)
{
    return index < PICTURE_FILTER_COUNT ? piccoletto_text(strings, FILTER_NAMES[index]) : "?";
}

const char* piccoletto_color_profile_label(const Localization* strings, uint32_t index)
{
    return index < PICTURE_COLOR_PROFILE_COUNT ? piccoletto_text(strings, COLOR_PROFILE_NAMES[index]) : "?";
}

void piccoletto_offscreen_label(double percent, char* out, size_t size)
{
    std::snprintf(out, size, "%g%%", percent);
}

const char* piccoletto_theme_name(const Localization* strings, RetroUiTheme theme)
{
    int32_t index = static_cast<int32_t>(theme);
    if (index < 0 || index >= static_cast<int32_t>(RetroUiTheme::count))
    {
        return "?";
    }
    return piccoletto_text(strings, THEME_NAMES[index]);
}
