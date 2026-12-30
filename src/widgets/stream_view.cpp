// REMOTE PLAY's picture (stream_view.h): the newest frame into a texture,
// drawn plain or through a shader preset.

#include "stream_view.h"

#include <cmath>

#include <SDL3/SDL_log.h>

#include "imgui.h"

#include "app_shell.h"
#include "game_view.h"
#include "hosts.h"
#include "touch_ui.h"
#include "viewport.h"

// The texture's size when it's made; a bigger frame makes a bigger one.
constexpr uint32_t START_CAPACITY_WIDTH = 512;
constexpr uint32_t START_CAPACITY_HEIGHT = 512;

static void free_texture(StreamView* view, AppShell* shell)
{
    // Both wait for the GPU: it may still be drawing them (frames in flight).
    video_output_destroy(&view->output, view->library, shell);
    video_texture_destroy(&view->texture, shell);
}

// A texture for this frame's format and size (a new one only when they change).
static bool ensure_texture(StreamView* view, AppShell* shell)
{
    bool fits = video_texture_created(&view->texture) && view->texture.format == view->format &&
                view->width <= view->texture.capacity_width && view->height <= view->texture.capacity_height;
    if (fits)
    {
        return true;
    }
    // The texture goes; the shader chain stays (only its images follow the size).
    video_texture_destroy(&view->texture, shell);
    uint32_t width = view->width > START_CAPACITY_WIDTH ? view->width : START_CAPACITY_WIDTH;
    uint32_t height = view->height > START_CAPACITY_HEIGHT ? view->height : START_CAPACITY_HEIGHT;
    if (!video_texture_format_supported(shell, view->format) ||
        !video_texture_create(&view->texture, shell, width, height, view->format, true))
    {
        if (!view->failed)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "REMOTE PLAY: no texture for the stream's format (%d), %ux%u",
                         static_cast<int>(view->format), width, height);
        }
        view->failed = true;
        return false;
    }
    view->failed = false;
    return true;
}

void stream_view_update(StreamView* view, Hosts* hosts, AppShell* shell)
{
    uint32_t input = 0;
    view->input = 0;
    if (!hosts_take_frame(hosts, &view->pixels, &view->width, &view->height, &view->format, &view->frame, &view->info, &input))
    {
        return;
    }
    if (view->width == 0 || view->height == 0 || !ensure_texture(view, shell) || !app_shell_acquire(shell))
    {
        return;   // the next frame tries again
    }
    if (video_texture_upload(&view->texture, shell, view->pixels.data(), view->width, view->height))
    {
        view->has_picture = true;
        view->input = input;
    }
}

// Stage `stage` holds `path` ("" = empty): loaded only when it differs (waits
// for the GPU). False when it failed (logged by VideoOutput; the stage is empty).
static bool hold_stage(StreamView* view, const ShaderLibrary* library, AppShell* shell, uint32_t stage, const char* path)
{
    if (*video_output_stage_preset(&view->output, stage) == path)
    {
        return true;
    }
    if (stage == 0)
    {
        view->profile_applied = PICTURE_COLOR_PROFILE_COUNT;   // a new pass 0 starts at its defaults
    }
    return video_output_load_stage(&view->output, library, shell, stage, path);
}

void stream_view_set_shader(StreamView* view, const ShaderLibrary* library, AppShell* shell, const char* preset_path,
                            uint32_t color_profile, ViewportFilter filter, const char* picture_folder)
{
    view->library = library;
    // Vulkan needs librashader; OpenGL ES runs its presets itself (the legacy
    // APK and the browser have no librashader).
    if (shell->api != GpuApi::gl && (library == nullptr || !library->loaded))
    {
        return;
    }
    bool gl = shell->api == GpuApi::gl;
    if (preset_path[0] == '\0')
    {
        view->failed_preset.clear();   // choosing it again retries it
    }
    // Pass 0 only for a color profile: without one the picture is drawn as
    // before (plain, or the preset alone), at no cost.
    bool pass0 = color_profile != PICTURE_COLOR_PROFILE_NONE && color_profile < PICTURE_COLOR_PROFILE_COUNT &&
                 picture_folder[0] != '\0';
    std::string folder = picture_folder;
    std::string pass0_path = pass0 ? folder + "/" + picture_pass0_preset(gl) : std::string();
    if (!hold_stage(view, library, shell, 0, pass0_path.c_str()))
    {
        pass0 = false;   // (logged) the picture goes on without it
    }
    // Stage 1: the preset, unless it failed; with pass 0 and no preset, the
    // final scale (pass 0 alone leaves the picture at the stream's size).
    std::string scale = pass0 ? folder + "/" + picture_scale_preset(filter, gl) : std::string();
    bool use_preset = preset_path[0] != '\0' && view->failed_preset != preset_path;
    if (use_preset && !hold_stage(view, library, shell, 1, preset_path))
    {
        view->failed_preset = preset_path;
        use_preset = false;
    }
    if (!use_preset)
    {
        hold_stage(view, library, shell, 1, scale.c_str());
    }

    // Pass 0's numbers: the profile's, the other controls at rest (OpenGL ES
    // has no defaults). Only after a load or a change of profile.
    if (!video_output_stage_loaded(&view->output, 0) || view->profile_applied == color_profile)
    {
        return;
    }
    for (uint32_t i = 0; i < PICTURE_PASS0_CONTROL_COUNT; i++)
    {
        video_output_set_param(&view->output, library, shell, 0, PICTURE_PASS0_CONTROLS[i].param, PICTURE_PASS0_CONTROLS[i].neutral);
    }
    float values[PICTURE_PROFILE_PARAM_COUNT] = {};
    picture_color_profile_params(color_profile, 1.0f, values);
    for (uint32_t i = 0; i < PICTURE_PROFILE_PARAM_COUNT; i++)
    {
        video_output_set_param(&view->output, library, shell, 0, PICTURE_PROFILE_PARAM_NAMES[i], values[i]);
    }
    view->profile_applied = color_profile;
}

void stream_view_set_picture(StreamView* view, ViewportScaling scaling, double max_offscreen, ViewportFilter filter)
{
    view->scaling = scaling;
    view->max_offscreen = max_offscreen;
    view->filter = filter;
}

bool stream_view_draw(StreamView* view, const TouchUi* ui, AppShell* shell, float x, float y, float width, float height)
{
    video_output_skip(&view->output);
    view->drawn = false;
    if (!view->has_picture || view->texture.ui_texture == 0 || !view->texture.has_content)
    {
        return false;
    }
    float scale = static_cast<float>(ui->scale);
    // The browser (and a high-DPI desktop) lays the UI out in points, not
    // in the screen's pixels: there ImGui's units are CSS pixels and the
    // framebuffer has devicePixelRatio times more. The picture is worked out
    // in the framebuffer's pixels, so a preset's last pass is as big as the
    // picture really is on screen and drawn 1:1. In ImGui's units a phone's
    // picture would be 2.6 times too small, its scanlines undersampled, and
    // then stretched by the GUI with nearest: moiré and banding.
    const ImGuiIO& io = ImGui::GetIO();
    float pixels_x = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
    float pixels_y = io.DisplayFramebufferScale.y > 0.0f ? io.DisplayFramebufferScale.y : 1.0f;
    // The rectangle already has the stream's aspect: SCALING decides how much
    // of it the picture takes (FULL fills it; the integer sizes may leave a
    // border or, INTEGER (OVER) / (AUTO), go past it, clipped below).
    ViewportInput input;
    input.frame_width = view->texture.content_width;
    input.frame_height = view->texture.content_height;
    input.core_aspect = view->info.aspect;
    input.window_width = static_cast<uint32_t>(std::lround(width * scale * pixels_x));
    input.window_height = static_cast<uint32_t>(std::lround(height * scale * pixels_y));
    input.aspect = ViewportAspect::stretch;
    input.scaling = view->scaling;
    input.max_offscreen_percent = view->max_offscreen;
    input.filter = view->filter;
    ViewportResult viewport;
    if (!viewport_compute(&input, &viewport))
    {
        return false;
    }
    // A shader preset when there's one and it can run; else the picture as is.
    video_output_set_vhs(&view->output, &view->vhs);
    if (!video_output_prepare(&view->output, shell, &view->texture, &viewport))
    {
        return false;
    }
    const ImGuiViewport* screen = ImGui::GetMainViewport();
    // The GPU work is recorded once prepared, as when the picture was drawn
    // here (stream_view_record), whether or not there's an image to show.
    // Placed on whole framebuffer pixels, then back in ImGui's units.
    float origin_x = std::round((screen->Pos.x + x * scale) * pixels_x);
    float origin_y = std::round((screen->Pos.y + y * scale) * pixels_y);
    ShownImage image;
    if (video_output_shown_image(&view->output, &view->texture, origin_x, origin_y, &image))
    {
        image.x /= pixels_x;
        image.y /= pixels_y;
        image.width /= pixels_x;
        image.height /= pixels_y;
        // Kept inside the rectangle (a picture bigger than it, INTEGER (OVER),
        // would cover the pad or the status line).
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PushClipRect(ImVec2(screen->Pos.x + x * scale, screen->Pos.y + y * scale),
                           ImVec2(screen->Pos.x + (x + width) * scale, screen->Pos.y + (y + height) * scale), true);
        game_view_draw_in_window(&image);
        draw->PopClipRect();
    }
    view->drawn = true;
    float pixel_x = static_cast<float>(viewport.width) / static_cast<float>(viewport.source_width) / pixels_x;
    float pixel_y = static_cast<float>(viewport.height) / static_cast<float>(viewport.source_height) / pixels_y;
    view->frame_x = (origin_x + static_cast<float>(viewport.x)) / pixels_x - static_cast<float>(viewport.source_x) * pixel_x;
    view->frame_y = (origin_y + static_cast<float>(viewport.y)) / pixels_y - static_cast<float>(viewport.source_y) * pixel_y;
    view->frame_width = pixel_x * static_cast<float>(input.frame_width);
    view->frame_height = pixel_y * static_cast<float>(input.frame_height);
    view->shown_x = x;
    view->shown_y = y;
    view->shown_width = width;
    view->shown_height = height;
    return true;
}

void stream_view_record(StreamView* view, AppShell* shell)
{
    if (view->drawn && app_shell_acquire(shell))
    {
        video_output_record(&view->output, view->library, shell, &view->texture);
    }
}

void stream_view_clear(StreamView* view)
{
    view->has_picture = false;
    video_output_skip(&view->output);
    view->drawn = false;
    view->info = NetStreamInfo{};
    view->width = 0;
    view->height = 0;
}

void stream_view_destroy(StreamView* view, AppShell* shell)
{
    free_texture(view, shell);
    stream_view_clear(view);
}
