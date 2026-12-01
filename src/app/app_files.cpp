// piccoletto's folder and the two files it keeps there (settings/piccoletto.cfg,
// settings/touch_layouts.cfg), and what follows the settings every frame.

#include "app_files.h"
#include "app.h"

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
    app->files.settings_folder = settings;
    app->files.settings_path = settings + "/piccoletto.cfg";
    // The touch pad's layouts, named as piccolo's (touch_layouts.cfg) so a file
    // can go from one app to the other; before 2026-11-30 layouts.cfg, moved
    // to the new name once.
    app->files.touch_layouts_path = settings + "/touch_layouts.cfg";
    std::string old_layouts = settings + "/layouts.cfg";
    if (!host_fs_exists(app->files.touch_layouts_path.c_str()) && host_fs_exists(old_layouts.c_str()))
    {
        if (host_fs_rename(old_layouts.c_str(), app->files.touch_layouts_path.c_str()))
        {
            SDL_Log("layouts.cfg is touch_layouts.cfg from now on (piccolo's name)");
        }
        else
        {
            app->files.touch_layouts_path = old_layouts;   // (can't move it: kept where it is)
        }
    }
}

// --- Loading and saving -----------------------------------------------------

void save_settings(App* app)
{
    // A file that exists but could not be read left the settings at their
    // defaults: saving them would replace the user's file.
    if (app->files.settings_path.empty() || app->files.settings_unreadable)
    {
        return;
    }
    piccoletto_settings_save(&app->settings, &app->files.settings_file);
    settings_file_save(&app->files.settings_file, app->files.settings_path.c_str(), "piccoletto's settings");
}

void save_layouts(App* app)
{
    if (app->files.touch_layouts_path.empty() || app->files.touch_layouts_unreadable)
    {
        return;
    }
    pad_layouts_save_file(&app->screens.layouts, &app->files.touch_layouts_file);
    settings_file_save(&app->files.touch_layouts_file, app->files.touch_layouts_path.c_str(), "piccoletto's pad layouts (EDIT LAYOUT)");
}

void load_files(App* app)
{
    if (!app->files.settings_path.empty())
    {
        app->files.settings_unreadable = !settings_file_load(&app->files.settings_file, app->files.settings_path.c_str());
    }
    piccoletto_settings_load(&app->settings, &app->files.settings_file);
    if (!app->files.touch_layouts_path.empty())
    {
        app->files.touch_layouts_unreadable = !settings_file_load(&app->files.touch_layouts_file, app->files.touch_layouts_path.c_str());
    }
    pad_layouts_load_file(&app->screens.layouts, &app->files.touch_layouts_file);
}

// Once at start, after every file was read (hosts.cfg too): the ones that are
// there but could not be read, and the card that says so.
void find_unreadable_files(App* app)
{
    const char* names[3] = {};
    int32_t count = 0;
    if (app->files.settings_unreadable)
    {
        names[count++] = "PICCOLETTO.CFG";
    }
    if (app->files.touch_layouts_unreadable)
    {
        names[count++] = "TOUCH_LAYOUTS.CFG";
    }
    if (app->hosts.known.info_unreadable)
    {
        names[count++] = "HOSTS.CFG";
    }
    app->files.error_files[0] = '\0';
    for (int32_t i = 0; i < count; i++)
    {
        size_t used = std::strlen(app->files.error_files);
        std::snprintf(app->files.error_files + used, sizeof(app->files.error_files) - used, "%s%s", i > 0 ? ", " : "", names[i]);
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s exists but could not be read: defaults for this run, nothing is saved over it",
                     names[i]);
    }
    app->files.error_open = count > 0;
}

// --- Following the settings -------------------------------------------------

// What follows the settings every frame: the theme, and the overlays' opacity
// where EDIT LAYOUT didn't set one.
void apply_settings(App* app)
{
    app->ui.palette = *retro_ui_theme_palette(app->settings.theme);
    retro_ui_set_palette(&app->ui.palette);   // once a frame: retroui's own drawing (DEVICES' ports view) uses it
    // The gamepad's focus (ImGui draws it around the button) in the theme's highlight.
    uint32_t focus = app->ui.palette.highlight;
    ImGui::GetStyle().Colors[ImGuiCol_NavCursor] = retro_ui_color_vec4(focus | 0xFF000000u);
    PadLayoutId overlays[2] = {PadLayoutId::remote_overlay_portrait, PadLayoutId::remote_overlay_landscape};
    for (int32_t i = 0; i < 2; i++)
    {
        pad_layout_set_default_alpha(pad_layouts_get(&app->screens.layouts, overlays[i]), app->settings.overlay_opacity);
    }
}
