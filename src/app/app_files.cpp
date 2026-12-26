// piccoletto's folder and its settings file (settings/piccoletto.cfg; the
// touch pad's is touch_pad.cpp's), and what follows the settings every frame.

#include "app_files.h"
#include "app.h"

#include "platform.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app_crash_log.h"
#include "app_paths.h"
#include "host_fs.h"
#include "imgui.h"
#include "piccoletto_settings.h"
#include "piccoletto_text.h"
#include "piccoletto_theme.h"
#include "retro_ui.h"
#include "settings_file.h"
#include "touch_pad.h"

// --- The folder -------------------------------------------------------------

// Where piccoletto kept its folder before it followed piccolo's rules:
// $XDG_DATA_HOME/piccoletto or ~/.local/share/piccoletto where there is a
// HOME (not on Android), else SDL's folder for the app. Only asked to move
// the user's settings once (move_old_settings).
static bool old_root(std::string* root)
{
    if (PICCOLETTO_FOLDER_UNDER_HOME &&
        app_paths_xdg_root(std::getenv("XDG_DATA_HOME"), std::getenv("HOME"), "piccoletto", root))
    {
        return true;
    }
    char* pref = SDL_GetPrefPath("multitap", "piccoletto");
    if (pref == nullptr)
    {
        return false;
    }
    *root = pref;
    SDL_free(pref);
    while (root->size() > 1 && root->back() == '/')
    {
        root->pop_back();
    }
    return true;
}

// The one-time move to piccolo's place: when `root`'s settings/ isn't there
// yet and the old place (old_root) has one, its files are copied (never over a
// file already there) into settings.moving/, which becomes settings/ only
// once everything is in: a copy cut halfway is tried again at the next start,
// never taken for the user's settings. The old folder is left for the user.
// False if the copy couldn't be done: piccoletto then keeps using the old
// folder (`*used_root` is set to it). On Linux both places are the same.
static void move_old_settings(const std::string& root, std::string* used_root)
{
    *used_root = root;
    std::string settings = root + "/settings";
    if (host_fs_access(settings.c_str()) != HostFsAccess::missing)
    {
        return;   // there (even unreadable: never copied over)
    }
    std::string old;
    if (!old_root(&old) || old == root)
    {
        return;
    }
    std::string old_settings = old + "/settings";
    if (!host_fs_is_directory(old_settings.c_str()))
    {
        return;
    }
    std::vector<HostFsEntry> entries;
    std::string moving = root + "/settings.moving";
    bool copied = host_fs_list_directory(old_settings.c_str(), &entries) && host_fs_make_directories(moving.c_str());
    for (size_t i = 0; copied && i < entries.size(); i++)
    {
        std::string from = old_settings + "/" + entries[i].name;
        std::string to = moving + "/" + entries[i].name;
        copied = host_fs_copy(from.c_str(), to.c_str());
    }
    if (copied)
    {
        copied = host_fs_rename(moving.c_str(), settings.c_str());
    }
    if (!copied)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Can't copy piccoletto's settings from %s to %s: still using the old folder",
                     old_settings.c_str(), settings.c_str());
        *used_root = old;
        return;
    }
    SDL_Log("piccoletto's settings copied from %s to %s (the old folder is left as it was)", old_settings.c_str(),
            settings.c_str());
}

// piccoletto's folder, with piccolo's rules (frontends-common's
// app_paths_root): Linux $XDG_DATA_HOME/piccoletto or
// ~/.local/share/piccoletto, Windows next to the program (portable), macOS
// Application Support/piccoletto, Android MULTITAP_DATA_DIR/piccoletto when
// the activity sets it, else the app's private folder. Its settings/ folder is
// made here, after the one-time move from the old place.
void find_files(App* app)
{
    std::string root;
    if (!app_paths_root("piccoletto", &root))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "No folder for piccoletto's settings: nothing will be saved");
        return;
    }
    move_old_settings(root, &root);
    std::string settings = root + "/settings";
    if (!host_fs_make_directories(settings.c_str()))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Can't create %s: nothing will be saved", settings.c_str());
        return;
    }
    app->files.root = root;
#if defined(PICCOLETTO_WINDOWS_DEBUG)
    app_debug_log_start((root + "/piccoletto-debug.log").c_str());   // Windows' debug build: always (as piccolo's)
#endif
    app->files.settings_folder = settings;
    app->files.settings_path = settings + "/piccoletto.cfg";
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

void load_files(App* app)
{
    if (!app->files.settings_path.empty())
    {
        // There but unreadable (host_fs_access: also a folder that can't be
        // entered, which settings_file_load would take for "no file") must
        // never look new and be saved over.
        const char* path = app->files.settings_path.c_str();
        app->files.settings_unreadable = host_fs_access(path) == HostFsAccess::unreadable ||
                                         !settings_file_load(&app->files.settings_file, path);
    }
    piccoletto_settings_load(&app->settings, &app->files.settings_file);
    touch_pad_load(&app->screens.touch_pad, app->files.settings_folder.c_str());
}

// Once at start, after every file was read (hosts.cfg too): the ones that are
// there but could not be read, and the card that says so.
void find_unreadable_files(App* app)
{
    const char* names[4] = {};
    int32_t count = 0;
    if (app->files.settings_unreadable)
    {
        names[count++] = "PICCOLETTO.CFG";
    }
    if (app->screens.touch_pad.unreadable)
    {
        names[count++] = "TOUCH_LAYOUTS.CFG";
    }
    if (app->hosts.known.info_unreadable)
    {
        names[count++] = "HOSTS.CFG";
    }
    // (This phone's key has its own line on the card: no defaults for it,
    // networking stays off.)
    int32_t settings_count = count;
    if (app->hosts.identity_unreadable)
    {
        names[count++] = "NET_IDENTITY.CFG";
    }
    if (count == 0)
    {
        return;   // nothing to say (and DEBUG's preview of the card, set before start, stays up)
    }
    app->files.error_files[0] = '\0';
    for (int32_t i = 0; i < settings_count; i++)
    {
        size_t used = std::strlen(app->files.error_files);
        std::snprintf(app->files.error_files + used, sizeof(app->files.error_files) - used, "%s%s", i > 0 ? ", " : "", names[i]);
    }
    for (int32_t i = 0; i < count; i++)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s exists but could not be read: %s for this run, nothing is saved over it",
                     names[i], i < settings_count ? "defaults" : "no networking");
    }
    app->files.error_identity = app->hosts.identity_unreadable;
    app->files.error_open = true;
}

// Later (PAIR's TRY AGAIN started networking, GENERATE PAIRING CODE read the
// key): this phone's key found unreadable since start gets the card too.
void tell_identity_unreadable(App* app)
{
    if (!app->hosts.identity_unreadable || app->files.error_identity)
    {
        return;
    }
    if (!app->files.error_open)
    {
        app->files.error_files[0] = '\0';   // (the others were told at start)
    }
    app->files.error_identity = true;
    app->files.error_open = true;
}

// --- Following the settings -------------------------------------------------

// LANGUAGE -> the screens' words. Only redone when the setting changes: AUTO
// asks the system and the .po file is read, which allocates. The user's copy
// of lang/ is in piccoletto's folder.
static void apply_language(App* app)
{
    if (app->settings.language == app->strings_setting)
    {
        return;
    }
    app->strings_setting = app->settings.language;
    AppLanguage language = piccoletto_settings_language(&app->settings);
    piccoletto_text_load_language(&app->strings, language, app->files.root.c_str());
    SDL_Log("Language: %s", app_language_key(language));
}

static int32_t percent(float share)
{
    return static_cast<int32_t>(std::lround(share * 100.0f));
}

// The touch pad's opacities: EDIT LAYOUT's sliders first (they win from
// then on, as piccolo's), else the theme's levels while none was set (the
// settings show them), then to the pad. The squares' look the same way, and
// EDIT LAYOUT's RESET.
static void apply_pad_look(App* app)
{
    PiccolettoSettings* settings = &app->settings;
    TouchPad* pad = &app->screens.touch_pad;
    if (pad->editor.look_changed)
    {
        pad->editor.look_changed = false;
        // (Saved when EDIT LAYOUT ends. SMOOTH alone leaves the theme's opacities in force.)
        int32_t* const levels[] = {&settings->pad_fill, &settings->pad_border, &settings->pad_labels, &settings->pad_background};
        const float values[] = {pad->look.fill, pad->look.border, pad->look.labels, pad->look.background};
        for (size_t i = 0; i < sizeof(levels) / sizeof(levels[0]); i++)
        {
            int32_t level = percent(values[i]);
            settings->pad_look_set = settings->pad_look_set || level != *levels[i];
            *levels[i] = level;
        }
        settings->pad_smooth = pad->look.smooth;
    }
    if (pad->editor.buttons_changed)
    {
        pad->editor.buttons_changed = false;
        settings->buttons_fill = percent(pad->buttons.fill);
        settings->buttons_border = percent(pad->buttons.border);
        settings->buttons_labels = percent(pad->buttons.labels);
        settings->buttons_size = percent(pad->buttons.size);
        settings->buttons_rounding = percent(pad->buttons.rounding);
    }
    if (pad->editor.request == PadEditorRequest::reset)
    {
        pad->editor.request = PadEditorRequest::none;
        touch_pad_reset(pad);
        PiccolettoSettings first;   // (as it comes)
        settings->pad_look_set = first.pad_look_set;
        settings->pad_smooth = first.pad_smooth;
        settings->buttons_fill = first.buttons_fill;
        settings->buttons_border = first.buttons_border;
        settings->buttons_labels = first.buttons_labels;
        settings->buttons_size = first.buttons_size;
        settings->buttons_rounding = first.buttons_rounding;
    }
    if (!settings->pad_look_set)
    {
        settings->pad_fill = static_cast<int32_t>(app->ui.palette.pad_fill);
        settings->pad_border = static_cast<int32_t>(app->ui.palette.pad_border_opacity);
        settings->pad_labels = static_cast<int32_t>(app->ui.palette.pad_labels);
        settings->pad_background = static_cast<int32_t>(app->ui.palette.pad_background_opacity);
    }
    PadLook look;
    look.fill = static_cast<float>(settings->pad_fill) / 100.0f;
    look.border = static_cast<float>(settings->pad_border) / 100.0f;
    look.labels = static_cast<float>(settings->pad_labels) / 100.0f;
    look.background = static_cast<float>(settings->pad_background) / 100.0f;
    look.smooth = settings->pad_smooth;
    PadButtonsLook buttons;
    buttons.fill = static_cast<float>(settings->buttons_fill) / 100.0f;
    buttons.border = static_cast<float>(settings->buttons_border) / 100.0f;
    buttons.labels = static_cast<float>(settings->buttons_labels) / 100.0f;
    buttons.size = static_cast<float>(settings->buttons_size) / 100.0f;
    buttons.rounding = static_cast<float>(settings->buttons_rounding) / 100.0f;
    touch_pad_set_look(pad, &look, &buttons);
    pad->squares.folded = settings->squares_folded;
}

// What follows the settings every frame: the words, the theme (with HD
// FONT), and the touch pad's opacities.
void apply_settings(App* app)
{
    apply_language(app);
    app->ui.palette = piccoletto_theme_palette(&app->settings);   // the theme, with HD FONT
    retro_ui_set_palette(&app->ui.palette);   // once a frame: retroui's own drawing (DEVICES' ports view) uses it
    // The gamepad's focus (ImGui draws it around the button) in the theme's highlight.
    uint32_t focus = app->ui.palette.highlight;
    ImGui::GetStyle().Colors[ImGuiCol_NavCursor] = retro_ui_color_vec4(focus | 0xFF000000u);
    apply_pad_look(app);
}
