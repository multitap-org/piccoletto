// THEME and HD FONT (piccoletto_theme.h).

#include "piccoletto_theme.h"

#include <cstdio>
#include <cstring>

#include "piccoletto_text.h"

void piccoletto_theme_pick(PiccolettoSettings* settings, RetroUiTheme theme)
{
    settings->theme = theme;
    settings->hd_font = retro_ui_theme_palette(theme)->hd_font;
    settings->hd_font_set = true;
}

bool piccoletto_theme_hd_font(const PiccolettoSettings* settings)
{
    return settings->hd_font_set ? settings->hd_font : retro_ui_theme_palette(settings->theme)->hd_font;
}

RetroUiPalette piccoletto_theme_palette(const PiccolettoSettings* settings)
{
    RetroUiPalette palette = *retro_ui_theme_palette(settings->theme);
    palette.hd_font = piccoletto_theme_hd_font(settings);
    return palette;
}

void piccoletto_theme_order(const Localization* strings, RetroUiTheme* order)
{
    // Fourteen names: an insertion sort, by bytes (as piccolo's list).
    int32_t count = static_cast<int32_t>(RetroUiTheme::count);
    for (int32_t i = 0; i < count; i++)
    {
        RetroUiTheme theme = static_cast<RetroUiTheme>(i);
        const char* name = piccoletto_theme_name(strings, theme);
        int32_t at = i;
        while (at > 0 && std::strcmp(piccoletto_theme_name(strings, order[at - 1]), name) > 0)
        {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = theme;
    }
}

void piccoletto_theme_label(const Localization* strings, RetroUiTheme theme, char* out, size_t size)
{
    const char* name = piccoletto_theme_name(strings, theme);
    if (retro_ui_theme_palette(theme)->hd_font)
    {
        // An HD theme says so in every list of themes (Andrés, 2026-12-15).
        std::snprintf(out, size, "%s %s", name, piccoletto_text(strings, Str::theme_hd_suffix));
    }
    else
    {
        std::snprintf(out, size, "%s", name);
    }
}
