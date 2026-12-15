// piccoletto's UI text in the current language (piccoletto_text.h).

#include "piccoletto_text.h"

#include <string>

#include <SDL3/SDL.h>

#include "host_fs.h"
#include "shader_presets.h"

// In RetroUiTheme's order; the console themes are named after the hardware
// their colors come from.
static const Str THEME_NAMES[] = {Str::theme_blue,          Str::theme_purple,        Str::theme_zsnes,
                                  Str::theme_black,         Str::theme_gray8,         Str::theme_red8,
                                  Str::theme_gray16a,       Str::theme_gray16b,       Str::theme_xenon_white,
                                  Str::theme_acid_black,    Str::theme_dolphin_white, Str::theme_dolphin_black,
                                  Str::theme_gray32,        Str::theme_monolith_black};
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

const char* piccoletto_theme_name(const Localization* strings, RetroUiTheme theme)
{
    int32_t index = static_cast<int32_t>(theme);
    if (index < 0 || index >= static_cast<int32_t>(RetroUiTheme::count))
    {
        return "?";
    }
    return piccoletto_text(strings, THEME_NAMES[index]);
}
