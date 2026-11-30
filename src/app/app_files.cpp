// piccoletto's folder and the two files it keeps there (settings/piccoletto.cfg,
// settings/layouts.cfg), and what follows the settings every frame.

#include "app_files.h"

#include "platform.h"

// --- The folder -------------------------------------------------------------

// piccoletto's folder, like piccolo's (frontends-common's app_paths.h):
// $XDG_DATA_HOME/piccoletto or ~/.local/share/piccoletto; where SDL keeps an
// app's files elsewhere (Android). Its settings/ folder is made here.
void find_files(App* app)
{
    std::string root;
    bool found = false;
    if (PICCOLETTO_FOLDER_UNDER_HOME)
    {
        // (Android apps may have a HOME that isn't theirs: only SDL's folder there.)
        found = app_paths_xdg_root(std::getenv("XDG_DATA_HOME"), std::getenv("HOME"), "piccoletto", &root);
    }
    if (!found)
    {
        char* pref = SDL_GetPrefPath("multitap", "piccoletto");
        if (pref == nullptr)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "No folder for piccoletto's settings: nothing will be saved");
            return;
        }
        root = pref;
        SDL_free(pref);
    }
    std::string settings = root + "/settings";
    if (!host_fs_make_directories(settings.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Can't create %s: nothing will be saved", settings.c_str());
        return;
    }
    app->settings_dir = settings;
    app->settings_path = settings + "/piccoletto.cfg";
    app->layouts_path = settings + "/layouts.cfg";
}

// --- Loading and saving -----------------------------------------------------

void save_settings(App* app)
{
    if (app->settings_path.empty())
    {
        return;
    }
    app_settings_save(&app->settings, &app->settings_file);
    settings_file_save(&app->settings_file, app->settings_path.c_str(), "piccoletto's settings");
}

void save_layouts(App* app)
{
    if (app->layouts_path.empty())
    {
        return;
    }
    pad_layouts_save_file(&app->layouts, &app->layouts_file);
    settings_file_save(&app->layouts_file, app->layouts_path.c_str(), "piccoletto's pad layouts (EDIT LAYOUT)");
}

void load_files(App* app)
{
    if (!app->settings_path.empty())
    {
        settings_file_load(&app->settings_file, app->settings_path.c_str());
    }
    app_settings_load(&app->settings, &app->settings_file);
    if (!app->layouts_path.empty())
    {
        settings_file_load(&app->layouts_file, app->layouts_path.c_str());
    }
    pad_layouts_load_file(&app->layouts, &app->layouts_file);
}

// --- Following the settings -------------------------------------------------

// What follows the settings every frame: the theme, and the overlays' opacity
// where EDIT LAYOUT didn't set one.
void apply_settings(App* app)
{
    app->ui.palette = *retro_ui_theme_palette(app->settings.theme);
    // The gamepad's focus (ImGui draws it around the button) in the theme's highlight.
    uint32_t focus = app->ui.palette.highlight;
    ImGui::GetStyle().Colors[ImGuiCol_NavCursor] = retro_ui_color_vec4(focus | 0xFF000000u);
    PadLayoutId overlays[2] = {PadLayoutId::remote_overlay_portrait, PadLayoutId::remote_overlay_landscape};
    for (int32_t i = 0; i < 2; i++)
    {
        pad_layout_set_default_alpha(pad_layouts_get(&app->layouts, overlays[i]), app->settings.overlay_opacity);
    }
}
