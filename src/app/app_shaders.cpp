// REMOTE PLAY's slow-preset check: a preset just applied that is too slow
// for this phone asks KEEP / REVERT.

#include "app_shaders.h"
#include "app.h"

#include "app_files.h"

// The display's refresh: what a frame drawn with a preset must keep up with
// (60 when SDL doesn't know).
double display_hz(App* app)
{
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(app->shell.window));
    return mode != nullptr && mode->refresh_rate > 1.0f ? static_cast<double>(mode->refresh_rate) : 60.0;
}

// Every frame in REMOTE PLAY: one loop for the slow shader check, a sample
// only while the stream's picture is drawn (not while connecting or waiting).
void measure_shader_check(App* app, bool drawing)
{
    double hz = display_hz(app);
    if (shader_check_loop(&app->shaders.check, drawing, SDL_GetTicksNS(), 1e9 / hz))
    {
        app->shaders.check_asked_ms = SDL_GetTicks();
        SDL_Log("Shader preset too slow: %.1f fps, target %.1f", 1e9 / app->shaders.check.measured_ns, hz);
    }
}

// KEEP: the preset stays (and becomes the one to go back to). REVERT: the
// last preset that was fine, saved.
void shader_check_answer(App* app, ShaderCheckChoice choice)
{
    shader_check_stop(&app->shaders.check);
    if (choice == ShaderCheckChoice::revert)
    {
        app->settings.shader = app->shaders.kept;
        app->shaders.reverted = true;
        save_settings(app);
        SDL_Log("Shader preset too slow: reverted");
    }
    else
    {
        app->shaders.kept = app->settings.shader;
    }
}

// Leaving REMOTE PLAY (or quitting from it) with the question still up
// reverts the preset NOW, before anything else saves the settings: left to
// update_stream's own check it would run after the quit had already saved
// the slow preset, and the next run would never check it again.
void shader_check_end(App* app)
{
    if (app->shaders.check.state == ShaderCheckState::asking)
    {
        shader_check_answer(app, ShaderCheckChoice::revert);
    }
}
