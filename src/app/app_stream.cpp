// REMOTE PLAY's picture: the pacing, the preset applied, the newest frame,
// the stream's last second for the pads' status.

#include "app_stream.h"
#include "app_debug.h"
#include "app.h"

#include "app_shaders.h"

#include <string>

#include <SDL3/SDL.h>

#include "app_shell.h"
#include "piccoletto_settings.h"
#include "net_timing.h"
#include "piccoletto_text.h"
#include "screen_effect_signal.h"
#include "shader_presets.h"
#include "stream_view.h"

// --- The display -----------------------------------------------------------

// The display's refresh: what a frame drawn with a preset must keep up with.
// The library's (in the browser it measures it: SDL doesn't know there); 60
// when nobody knows.
double display_hz(App* app)
{
    double hz = app_shell_display_refresh_hz(&app->shell);
    return hz > 1.0 ? hz : 60.0;
}

// --- Pacing -----------------------------------------------------------------

// REMOTE PLAY's pacing (SETTINGS), applied only while it's open: the
// picture queue, frames in flight, whether the next frame starts late. Not
// saved anywhere; leaving puts the defaults back.
static void apply_pacing(App* app)
{
    bool playing = app->screen == Screen::remote_play;
    StreamPacing pacing = playing ? app->settings.pacing : StreamPacing::balanced;
    StreamPacingPlan plan = stream_pacing_plan(pacing, FRAMES_IN_FLIGHT);
    uint32_t in_flight = plan.in_flight;
    bool start_late = plan.start_late;
    hosts_set_frame_queue(&app->hosts, plan.queue);
    // And on the host, for this stream only (stream_tuning; piccolo's
    // settings aren't touched): SMOOTH keeps the host's own frame delay,
    // BALANCED and LATENCY ask for its AUTO search (run-ahead later).
    if (playing)
    {
        NetStreamTuning tuning;
        tuning.delay = plan.host_delay ? NetStreamDelay::host : NetStreamDelay::automatic;
        hosts_set_stream_tuning(&app->hosts, &tuning);
    }
    if (app_shell_frames_in_flight(&app->shell) != in_flight || app_shell_wait_for_present(&app->shell) != start_late)
    {
        app_shell_set_frames_in_flight(&app->shell, in_flight);
        app_shell_set_wait_for_present(&app->shell, start_late);
        SDL_Log("REMOTE PLAY pacing: %s", pacing == StreamPacing::latency ? "latency" :
                                         (pacing == StreamPacing::smooth ? "smooth" : "balanced"));
    }
}

// --- The stream each frame --------------------------------------------------

// How long the modes' connection has heard nothing from the host (0 =
// heard, or no mode). DEBUG's CONNECTING held fakes it: a silence that
// starts over when its countdown ends.
static uint32_t modes_silent_ms(App* app, uint64_t now_ms)
{
    if (app->screen != Screen::gamepad && app->screen != Screen::remote_play)
    {
        return 0;
    }
    if (app->testing_silent_since != 0)
    {
        uint64_t loop_ms = NET_SESSION_HOLD_MS - NET_SESSION_SILENT_MS;
        return NET_SESSION_SILENT_MS + static_cast<uint32_t>((now_ms - app->testing_silent_since) % loop_ms);
    }
    return hosts_pad_link(&app->hosts).silent_ms;
}

// Whether the modes' connection is there to hold (DEBUG's preview: always).
static bool modes_connected(App* app)
{
    if (app->screen != Screen::gamepad && app->screen != Screen::remote_play)
    {
        return false;
    }
    return app->testing_silent_since != 0 || hosts_pad_link(&app->hosts).state == LinkShown::ready;
}

// Every 5 s in REMOTE PLAY, the log says what arrived (Andrés, 2026-12-17:
// 33 fps from a host at 60 through the beacon). The host logs its side
// ("Stream (host): ..."); the two lines together tell a host that can't keep
// up (its frames span 2 host loops each, nothing lost) from a link that
// can't carry it (frames lost, or the round trip climbing).
static void log_stream_rates(App* app, const NetClientStreamStats* stats, double now)
{
    if (app->screen != Screen::remote_play || app->hosts.link.status != LinkStatus::ready ||
        stats->frames < app->stream.logged.frames)
    {
        app->stream.logged = *stats;
        app->stream.logged_at = now;
        return;
    }
    double seconds = now - app->stream.logged_at;
    if (seconds < 5.0)
    {
        return;
    }
    const NetClientStreamStats* was = &app->stream.logged;
    uint32_t frames = stats->frames - was->frames;
    uint32_t spanned = stats->host_frames - was->host_frames;
    double decode_ms = frames > 0 ? static_cast<double>(stats->decode_ns - was->decode_ns) / frames / 1e6 : 0.0;
    SDL_Log("Stream (piccoletto): %.1f fps whole, %.2f host loops each, %u lost, %u not shown, %u keyframe asks; "
            "%.2f Mbit/s; decode %.2f ms (%.2f at most); round trip %u ms, loss %.0f%%; via %s",
            frames / seconds, frames > 0 ? static_cast<double>(spanned) / frames : 0.0, stats->lost - was->lost,
            stats->skipped - was->skipped, stats->keyframe_requests - was->keyframe_requests,
            static_cast<double>(stats->bytes - was->bytes) * 8.0 / seconds / 1e6, decode_ms,
            static_cast<double>(stats->decode_max_ns) / 1e6, static_cast<unsigned>(app->hosts.link.stats.round_trip_ms),
            app->hosts.link.stats.loss * 100.0,
            app->hosts.net.client.via_signal ? "WebRTC" : app->hosts.net.client.via_beacon ? "the beacon (UDP)" : "the LAN");
    app->stream.logged = *stats;
    app->stream.logged_at = now;
}

// REMOTE PLAY: the newest picture uploaded; the stream's shape, or why
// there's no picture. GAMEPAD and REMOTE PLAY: CONNECTING held while the
// host is silent.
void update_stream(App* app)
{
    RemoteStream* stream = &app->stream.shape;
    stream->view = &app->stream.view;
    stream->shell = &app->shell;
    apply_pacing(app);
    held_connecting_update(&app->stream.held, modes_silent_ms(app, SDL_GetTicks()), modes_connected(app), SDL_GetTicks());
    // TUNING out of the mode (leave_mode), over whatever else plays; HOME at its end.
    app->stream.held.tuning = false;
    if (app->stream.leaving)
    {
        ScreenEffectParams tuning;
        if (screen_effect_tuning_at(SDL_GetTicks() - app->stream.leaving_start_ms, &tuning))
        {
            app->stream.held.params = tuning;
            app->stream.held.caption = ScreenEffectCaption{};
            app->stream.held.tuning = true;
        }
        else
        {
            go_to(app, Screen::home);
            return;
        }
    }
    if (app->screen != Screen::remote_play)
    {
        if (app->shaders.check.state == ShaderCheckState::asking)
        {
            shader_check_answer(app, ShaderCheckChoice::revert);   // left without answering: the safe choice
        }
        app->shaders.check.last_ns = 0;   // (the next loop in REMOTE PLAY isn't a sample)
        return;
    }
    StreamView* view = &app->stream.view;
    // The shader stages: loaded only when the choice changes (it waits for the
    // GPU): the preset, and pass 0 for a COLOR PROFILE with the final scale
    // for the FILTER when there's no preset.
    bool stages_changed = app->settings.shader != app->shaders.applied ||
                          app->settings.color_profile != app->shaders.profile_applied ||
                          app->settings.filter != app->shaders.filter_applied;
    if (app->settings.shader != app->shaders.applied)
    {
        // A change (not the first load): measure the new preset; NONE needs no check.
        if (app->shaders.applied >= 0 && app->settings.shader != 0 && !app->shaders.reverted)
        {
            if (app->shaders.check.state == ShaderCheckState::idle)
            {
                app->shaders.kept = app->shaders.applied;
            }
            shader_check_start(&app->shaders.check);
        }
        else
        {
            shader_check_stop(&app->shaders.check);
        }
        app->shaders.reverted = false;
        app->shaders.applied = app->settings.shader;
        const ShaderPreset* preset = shader_preset(app->settings.shader_gl, app->settings.shader);
        app->shaders.path = preset->key[0] != '\0' ? app->shaders.presets_folder + "/" + preset->key : std::string();
    }
    if (stages_changed)
    {
        app->shaders.profile_applied = app->settings.color_profile;
        app->shaders.filter_applied = app->settings.filter;
        stream_view_set_shader(view, &app->shaders.library, &app->shell, app->shaders.path.c_str(), app->settings.color_profile,
                               picture_filter(app->settings.filter), app->shaders.picture_folder.c_str());
    }
    stream_view_set_picture(view, picture_scaling(app->settings.scaling), app->settings.max_offscreen,
                            picture_filter(app->settings.filter));
    stream_view_update(view, &app->hosts, &app->shell);
    // Another console on the host (a PORT MANAGER move): TUNING.
    uint64_t now_ms = SDL_GetTicks();
    if (app->hosts.stream.console_changes != app->stream.console_changes)
    {
        app->stream.console_changes = app->hosts.stream.console_changes;
        app->stream.tuning = true;
        app->stream.tuning_start_ms = now_ms;
    }
    view->effect = ScreenEffectParams{};
    if (app->stream.tuning)
    {
        app->stream.tuning = screen_effect_tuning_at(now_ms - app->stream.tuning_start_ms, &view->effect);
    }
    if (held_connecting_shown(&app->stream.held))
    {
        // CONNECTING held on the picture (its caption is drawn over it, app_ui.cpp).
        const ScreenEffectParams* held = &app->stream.held.params;
        view->effect.noise = held->noise > view->effect.noise ? held->noise : view->effect.noise;
        view->effect.seed = held->seed;
        view->effect.roll = held->roll;   // (the entrance's CONNECTING rolls the picture)
        view->effect.tracking_y = held->tracking_y;
        view->effect.tracking_height = held->tracking_height;
        view->effect.tracking_fill = held->tracking_fill;
    }
    measure_shader_check(app, view->has_picture);
    // The last second's rates, for the status line.
    double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
    if (now - app->stream.sampled >= 1.0)
    {
        NetClientStreamStats stats;
        hosts_stream_stats(&app->hosts, &stats);
        double seconds = app->stream.sampled > 0.0 ? now - app->stream.sampled : 1.0;
        bool continued = stats.frames >= app->stream.last.frames;   // not restarted since
        PadLink* rates = &app->stream.rates;
        rates->streaming = app->hosts.link.status == LinkStatus::ready && continued;
        rates->fps = continued ? static_cast<uint32_t>((stats.frames - app->stream.last.frames) / seconds + 0.5) : 0;
        rates->kbps = continued ? static_cast<uint32_t>(static_cast<double>(stats.bytes - app->stream.last.bytes) * 8.0 /
                                                        seconds / 1000.0)
                                : 0;
        rates->lost = continued ? stats.lost - app->stream.last.lost : 0;
        uint32_t frames = continued ? stats.frames - app->stream.last.frames : 0;
        rates->decode_us = frames > 0 ? static_cast<uint32_t>((stats.decode_ns - app->stream.last.decode_ns) / frames / 1000) : 0;
        rates->not_shown = continued ? stats.skipped - app->stream.last.skipped : 0;
        rates->audio_gaps = continued && stats.audio_gaps >= app->stream.last.audio_gaps
                                ? stats.audio_gaps - app->stream.last.audio_gaps
                                : 0;
        log_stream_rates(app, &stats, now);
        app->stream.last = stats;
        app->stream.sampled = now;
    }
    if (view->has_picture && view->width > 0 && view->height > 0)
    {
        stream->width = static_cast<int32_t>(view->width);
        stream->height = static_cast<int32_t>(view->height);
        double aspect = view->info.aspect > 0.0 ? view->info.aspect
                                                : static_cast<double>(view->width) / static_cast<double>(view->height);
        stream->aspect = static_cast<float>(aspect);
        SDL_snprintf(stream->label, sizeof(stream->label), "%.2f", aspect);
        stream->aspect_label = stream->label;
        stream->status = nullptr;
        return;
    }
    if (app->testing && app->hosts.link.status != LinkStatus::ready)
    {
        stream->status = nullptr;   // --screen without a host: the placeholder
    }
    else if (app->hosts.link.status != LinkStatus::ready)
    {
        stream->status = piccoletto_text(&app->strings, Str::stream_connecting);
    }
    else if (hosts_game_running(&app->hosts) == 0)
    {
        stream->status = piccoletto_text(&app->strings, Str::stream_no_game);
    }
    else
    {
        stream->status = piccoletto_text(&app->strings, Str::stream_waiting_picture);
    }
}

// --- The pads' status -------------------------------------------------------

// The connection as the pads' status shows it; in REMOTE PLAY with the
// stream's last second.
PadLink current_link(App* app)
{
    PadLink link = hosts_pad_link(&app->hosts);
    if (app->screen == Screen::remote_play)
    {
        link.streaming = app->stream.rates.streaming;
        link.fps = app->stream.rates.fps;
        link.kbps = app->stream.rates.kbps;
        link.lost = app->stream.rates.lost;
        link.audio_gaps = app->stream.rates.audio_gaps;
        link.decode_us = app->stream.rates.decode_us;
        link.not_shown = app->stream.rates.not_shown;
        // The host's last second (stream_stats), when it's fresh: 3 s at most.
        const HostsStream* stream = &app->hosts.stream;
        double now = static_cast<double>(SDL_GetTicks()) / 1000.0;
        if (!app->testing_stats && stream->host_stats_at >= 0.0 && now - stream->host_stats_at < 3.0)
        {
            const NetStreamHostStats* host = &stream->host_stats;
            link.host_known = true;
            link.host_game_fps_100 = host->game_fps_100;
            link.host_coded_fps_100 = host->coded_fps_100;
            link.host_code_us = host->code_ms_100 * 10;
            link.host_skipped = host->replaced + host->held + host->too_big;
            link.host_sent_fps_100 = host->sent_fps_100;
            link.host_pending = host->pending;
        }
        if (app->testing_stats)
        {
            debug_stream_stats(&link);   // MENU > DEBUG > REMOTE PLAY STATS: example numbers
        }
        link.headless = app->hosts.stream.headless_on && app->hosts.stream.headless_yours;
        NetStreamTuning tuning;
        if (hosts_stream_tuning_result(&app->hosts, &tuning))
        {
            link.delay_ms = tuning.delay_ms;
        }
    }
    return link;
}
