// piccoletto: piccolo's companion app (a pad, remote play and the devices'
// ports for the piccolos it is paired with; it runs no games itself).

#include <SDL3/SDL_main.h>

#include "app.h"
#include "app_files.h"
#include "app_hosts.h"
#include "app_input.h"
#include "app_ui_modes.h"
#include "app_pair.h"
#include "app_stream.h"
#include "app_ui.h"
#include "app_web.h"
#include "platform.h"

#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "app_assets.h"
#include "app_icon.h"
#include "app_links.h"
#include "app_loop.h"
#include "app_shell.h"
#include "app_storage.h"
#include "haptics.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "piccoletto_version.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"
#include "real_gamepad.h"
#include "retro_ui.h"
#include "shader_presets.h"
#include "stream_view.h"
#include "touch_fingers.h"
#include "touch_pad.h"
#include "touch_ui.h"
#include "web_shell.h"

// --- The options ------------------------------------------------------------

// Desktop testing: --screen <name> opens on that screen (main has the names
// that are a screen with example data: pair-typing, devices...), --landscape
// starts with the window turned, --aspect W:H sets the stream's shape (4:3,
// 8:7, 2:3 for the DS...), --edit opens GAMEPAD / REMOTE PLAY in EDIT LAYOUT.
// --pair-link and --join open a link (Android's intents arrive that way).
static bool parse_screen(const char* name, Screen* screen)
{
    static const char* const NAMES[] = {"home", "pair", "gamepad", "remote_play", "settings"};
    static const Screen SCREENS[] = {Screen::home, Screen::pair, Screen::gamepad, Screen::remote_play, Screen::settings};
    for (int32_t i = 0; i < 5; i++)
    {
        if (SDL_strcmp(name, NAMES[i]) == 0)
        {
            *screen = SCREENS[i];
            return true;
        }
    }
    return false;
}

static bool parse_aspect(const char* text, RemoteStream* stream)
{
    int width = 0;
    int height = 0;
    if (SDL_sscanf(text, "%d:%d", &width, &height) != 2 || width <= 0 || height <= 0)
    {
        return false;
    }
    stream->aspect = static_cast<float>(width) / static_cast<float>(height);
    stream->aspect_label = text;
    // The label's picture size: SNES-like, or the DS's two screens for 2:3.
    if (width == 2 && height == 3)
    {
        stream->width = 256;
        stream->height = 384;
    }
    return true;
}

// --- The loop ---------------------------------------------------------------

// One frame: called by app_loop_run until it returns false (a plain loop on
// the desktop and Android, the browser's animation frames in the web build).
static bool app_frame(App* app)
{
    if (!app->running)
    {
        return false;
    }
    handle_events(app);
    // The network first, as piccolo (net_update before begin_frame): a frame
    // skipped (minimized) still reads it.
    double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
    hosts_update(&app->hosts, now);
    hosts_follow(app);
    if (!app_shell_begin_frame(&app->shell))
    {
        return app->running;
    }
    const ImGuiIO& io = ImGui::GetIO();
    app->ui.scale = touch_ui_scale_for(io.DisplaySize.x, io.DisplaySize.y);
    apply_settings(app);
    real_gamepad_update(&app->input.gamepad);
    update_gamepad_ui(app, SDL_GetTicks());
    if (app->web.active)
    {
        run_web_commands(app);
    }
    update_stream(app);
    if (app->screen == Screen::pair)
    {
        pair_update(app);   // before PAIR is shown, by the screen or by the page
    }
    draw_screen(app);
    stream_view_record(&app->stream.view, &app->shell);
    send_pad(app);
    if (app->input.fingers.presses > 0 && app->settings.vibrate)
    {
        haptics_buzz(&app->input.haptics);
    }
    touch_fingers_end_frame(&app->input.fingers);
    if (app->web.active)
    {
        publish_web_state(app);
    }

    uint32_t background = app->web.active ? 0xFF000000u : app->ui.palette.background;
    ImVec4 background_color = retro_ui_color_vec4(background);
    ClearColor clear = {background_color.x, background_color.y, background_color.z, 1.0f};
    if (!app_shell_present(&app->shell, clear))
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Fatal rendering error, exiting");
        return false;
    }
    return app->running;
}

static bool app_frame_callback(void* data)
{
    return app_frame(static_cast<App*>(data));
}

// The browser is leaving (app_loop_on_leave): what piccoletto writes when a
// screen closes, written now, since its exit never runs there (a layout being
// edited, SETTINGS). The paired hosts are written when they change.
static void app_save_on_leave(void* data, bool unloading)
{
    (void)unloading;
    App* app = static_cast<App*>(data);
    save_settings(app);
    touch_pad_save(&app->screens.touch_pad);
    app_storage_flush();
}

// --- Start and quit ---------------------------------------------------------

// What the command line asked for (and, in the browser, the page's link).
struct AppOptions
{
    Screen      first = Screen::home;
    std::string link_beacon;   // opened with a link: its beacon (open_link)
    std::string join_link;     // opened with a guest link (--join, or the browser's #join=)
    bool        landscape = false;
    bool        edit = false;
    bool        open_devices = false;
};

// The testing options that are a screen with example data set that up in
// `app` too (app->testing, PAIR's example step, THEME's list open).
static void parse_options(App* app, int argc, char** argv, AppOptions* options)
{
    Screen first = Screen::home;
    std::string link_beacon;
    std::string join_link;
    bool landscape = false;
    bool edit = false;
    bool open_devices = false;
    for (int i = 1; i < argc; i++)
    {
        if (SDL_strcmp(argv[i], "--landscape") == 0)
        {
            landscape = true;
        }
        else if (SDL_strcmp(argv[i], "--edit") == 0)
        {
            edit = true;
        }
        else if (SDL_strcmp(argv[i], "--screen") == 0 && i + 1 < argc && parse_screen(argv[i + 1], &first))
        {
            app->testing = true;
            i++;
        }
        else if (SDL_strcmp(argv[i], "--screen") == 0 && i + 1 < argc && SDL_strcmp(argv[i + 1], "remote_play-watching") == 0)
        {
            // REMOTE PLAY as a host that gave no GAMEPAD shows it (no host needed).
            first = Screen::remote_play;
            app->testing = true;
            app->testing_watch = true;
            i++;
        }
        else if (SDL_strcmp(argv[i], "--screen") == 0 && i + 1 < argc && SDL_strncmp(argv[i + 1], "pair-", 5) == 0)
        {
            // A PAIR step with example data (no device needed).
            static const char* const EXAMPLES[3] = {"pair-typing", "pair-code", "pair-paired"};
            for (int32_t e = 0; e < 3; e++)
            {
                app->pair.example = SDL_strcmp(argv[i + 1], EXAMPLES[e]) == 0 ? e + 1 : app->pair.example;
            }
            first = Screen::pair;
            app->testing = true;
            i++;
        }
        else if (SDL_strcmp(argv[i], "--screen") == 0 && i + 1 < argc && SDL_strcmp(argv[i + 1], "devices") == 0)
        {
            // DEVICES over GAMEPAD, with an example list (no host needed).
            first = Screen::gamepad;
            app->testing = true;
            open_devices = true;
            i++;
        }
        else if (SDL_strcmp(argv[i], "--screen") == 0 && i + 1 < argc && SDL_strcmp(argv[i + 1], "settings-themes") == 0)
        {
            first = Screen::settings;   // SETTINGS with THEME's list open
            app->screens.settings.theme_list_open = true;
            i++;
        }
        else if (SDL_strcmp(argv[i], "--pair-link") == 0 && i + 1 < argc)
        {
            // Opened with a link (Android: piccoletto://pair): PAIR, its
            // beacon the one INTERNET goes through (open_link). A link that
            // isn't one is still the option's argument: taken and said, not
            // left to the usage branch as a stray argument.
            if (hosts_link_beacon(argv[i + 1], &link_beacon))
            {
                first = Screen::pair;
            }
            else
            {
                SDL_Log("--pair-link: that isn't a pairing link, ignored");
            }
            i++;
        }
        else if (SDL_strcmp(argv[i], "--join") == 0 && i + 1 < argc)
        {
            // A guest link (Android: piccoletto://join, PiccolettoActivity).
            join_link = argv[i + 1];
            i++;
        }
        else if (SDL_strcmp(argv[i], "--aspect") == 0 && i + 1 < argc && parse_aspect(argv[i + 1], &app->stream.shape))
        {
            i++;
        }
        else if (app_links_is_link(argv[i], "piccoletto"))
        {
            // A bare piccoletto:// link (the desktop's handler: Exec=piccoletto %u,
            // Windows' registry): app_links_start takes it in main.
        }
        else
        {
            SDL_Log("Usage: piccoletto [--screen home|pair|pair-typing|pair-code|pair-paired|gamepad|remote_play|devices|settings|settings-themes] [--landscape] [--aspect W:H] [--edit] [--pair-link LINK] [--join LINK]");
        }
    }
    options->first = first;
    options->link_beacon = link_beacon;
    options->join_link = join_link;
    options->landscape = landscape;
    options->edit = edit;
    options->open_devices = open_devices;
}

// Everything up to the first frame: the window, the font, the files, the
// network, the shaders, the first screen. False if piccoletto can't start
// (no window, no font); app_shutdown then closes what was opened.
static bool app_startup(App* app, const AppOptions* options)
{
    Screen first = options->first;
    std::string link_beacon = options->link_beacon;
    std::string join_link = options->join_link;
    bool landscape = options->landscape;
    bool edit = options->edit;
    bool open_devices = options->open_devices;

    // A phone-shaped window on the desktop (2 window pixels per dp).
    AppShellConfig config = {};
    config.name          = "piccoletto";
    config.version       = PICCOLETTO_VERSION;
    config.identifier    = "site.multitap.piccoletto";
    config.icons         = app_icon_images;   // the window's icon (the taskbar, Alt-Tab)
    config.icon_count    = app_icon_image_count;
    config.window_width  = landscape ? 900 : 420;
    config.window_height = landscape ? 420 : 900;

    if (!pixel_font_init())
    {
        return false;
    }
    app->shell_tried = true;
    if (!app_shell_create(&app->shell, &config))
    {
        return false;
    }
    // A build from a branch other than main has the branch in its version
    // ("0.1-piccoletto"): show it in the window title, so a test build says
    // which branch made it (as piccolo does).
    if (SDL_strchr(PICCOLETTO_VERSION, '-') != nullptr)
    {
        SDL_SetWindowTitle(app->shell.window, "piccoletto " PICCOLETTO_VERSION);
    }
    app->ui.font = pixel_font_imgui_add();
    if (app->ui.font == nullptr)
    {
        return false;
    }
    app_loop_prepare_window(app->shell.window);
    ImGui::GetIO().IniFilename = nullptr;   // no window layout to remember: every screen is full screen
    // Gamepads for navigation are handed over by hand (update_gamepad_ui), none until then.
    ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
    if (PICCOLETTO_FULL_SCREEN_ALWAYS)
    {
        // Full screen on a phone: SDL's activity hides the status and navigation
        // bars (immersive) only for a fullscreen window.
        if (!SDL_SetWindowFullscreen(app->shell.window, true))
        {
            SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "SDL_SetWindowFullscreen failed: %s", SDL_GetError());
        }
    }
    find_files(app);
    // The shader list follows the GPU path (OpenGL ES: .glpreset).
    app->settings.shader_gl = app->shell.api == GpuApi::gl;
    load_files(app);
    if (!app->files.settings_folder.empty())
    {
        NetDeviceInfo info;
        device_info(app, &info);
        hosts_create(&app->hosts, app->files.settings_folder.c_str(), &info);
    }
    find_unreadable_files(app);
    haptics_open(&app->input.haptics);
    // librashader (REMOTE PLAY SHADER): next to the program, or where the
    // system finds it (Android: the APK's lib folder). Without it, no shaders.
    {
        std::vector<std::string> folders;
        const char* base = SDL_GetBasePath();
        if (base != nullptr)
        {
            folders.push_back(base);
            app->shaders.presets_folder = std::string(base) + "shaders/" + shader_presets_folder(app->settings.shader_gl);
        }
        shader_library_load(&app->shaders.library, folders);
        // The presets live in the APK; librashader reads plain files.
        if (PICCOLETTO_PRESETS_IN_APK && !app->files.settings_folder.empty())
        {
            std::string root = app->files.settings_folder + "/../";
            const char* const asset_folders[1] = {"shaders"};
            app_assets_unpack(asset_folders, 1, root.c_str(), app_assets_apk_stamp());
            app->shaders.presets_folder = root + "shaders/" + shader_presets_folder(app->settings.shader_gl);
        }
    }

    if (PICCOLETTO_BROWSER)
    {
        // The browser: a page opened with a link after '#' (open_link) opens PAIR.
        char hash[2048];
        bool have_link = platform_start_link(hash, sizeof(hash));
        if (have_link && net_guest_link_looks_like(hash))
        {
            // A guest link from the join page (#join=<room>.<token>): taken,
            // then the '#' cleared so a reload or a bookmark doesn't keep the token.
            join_link = hash;
            platform_clear_start_link();
        }
        else if (have_link && hosts_link_beacon(hash, &link_beacon))
        {
            first = Screen::pair;
        }
    }
    go_to(app, first);
    app->pair.pairing.beacon = link_beacon;
    if (!join_link.empty())
    {
        open_link(app, join_link.c_str());
    }
    app->screens.touch_pad.editor.active = edit && (first == Screen::gamepad || first == Screen::remote_play);
    app->overlays.devices_open = open_devices;
    app->started = true;
    return true;
}

// The one way out, after the loop or after a start that failed: closes what
// was opened, in the order quitting always had. (The browser never gets
// here: its page is closed; app_save_on_leave saves there.)
static void app_shutdown(App* app)
{
    if (app->started)
    {
        go_to(app, Screen::home);   // saves what the current screen holds (settings, a layout being edited)
        haptics_close(&app->input.haptics);
        hosts_destroy(&app->hosts);
        stream_view_destroy(&app->stream.view, &app->shell);
        shader_library_unload(&app->shaders.library);
        real_gamepad_close(&app->input.gamepad);
    }
    if (app->shell_tried)
    {
        app_shell_destroy(&app->shell);
    }
    app_links_stop(&app->links);
    web_shell_attach(nullptr);   // the page's functions must not find an App that is gone
    delete app;
}

int main(int argc, char** argv)
{
    SDL_Log("piccoletto %s", PICCOLETTO_VERSION);
    app_storage_init("piccoletto");   // the browser: piccoletto's folder on OPFS

    App* app = new App{};
    web_shell_attach(&app->web);
    // The browser: the page has the controls (web_shell.h), unless it was
    // opened with ?ui=app (piccoletto's own screens in the canvas, as before).
    // Elsewhere false, which is WebShell's default.
    app->web.active = platform_page_has_controls();
    touch_pad_init(&app->screens.touch_pad);

    AppOptions options;
    parse_options(app, argc, argv, &options);
    // piccoletto:// links (u10, as piccolo's): a later launch with a link hands
    // it to the copy already running and quits; the link this one was opened
    // with is queued (open_link takes it on the first frame).
    if (!app_links_start(&app->links, "piccoletto", app_links_from_args(argc, argv, "piccoletto")))
    {
        SDL_Log("Links: handed to the piccoletto already running");
        web_shell_attach(nullptr);
        delete app;
        return 0;
    }
    app_links_register("piccoletto", "piccoletto");   // Windows: this program opens piccoletto:// links (per user)
    if (!app_startup(app, &options))
    {
        app_shutdown(app);
        return 1;
    }
    app->running = true;
    app_loop_on_leave(app_save_on_leave, app);
    app_loop_run(app_frame_callback, app);   // the browser: never returns
    app_shutdown(app);
    return 0;
}
