// A small file from an https address, without waiting for it (platform_fetch.h).

#include "platform_fetch.h"

#include <SDL3/SDL_log.h>
#include <SDL3/SDL_platform_defines.h>

#include "host_fs.h"

#if defined(SDL_PLATFORM_EMSCRIPTEN)
#include <emscripten/em_js.h>
#elif PICCOLETTO_HTTP
#include "net_http.h"
#endif

// --- Where it runs ----------------------------------------------------------

#if defined(SDL_PLATFORM_EMSCRIPTEN)

EM_JS_DEPS(platform_fetch, "$UTF8ToString,$FS");

// The states by path in Module: 1 running, 2 done, 3 failed.
EM_JS(void, fetch_js_start, (const char* url_text, const char* path_text, int max_bytes), {
    var url = UTF8ToString(url_text);
    var path = UTF8ToString(path_text);
    var states = Module.piccoletto_fetches || (Module.piccoletto_fetches = {});
    states[path] = 1;
    fetch(url, { mode: "cors", cache: "no-store", credentials: "omit" }).then(function(response) {
        if (!response.ok)
        {
            throw new Error("HTTP " + response.status);
        }
        return response.arrayBuffer();
    }).then(function(buffer) {
        if (buffer.byteLength > max_bytes)
        {
            throw new Error("too large");
        }
        FS.writeFile(path, new Uint8Array(buffer));
        states[path] = 2;
    }).catch(function(error) {
        console.log("Network: " + url + " didn't come (" + error.message + ")");
        states[path] = 3;
    });
});

EM_JS(int, fetch_js_state, (const char* path_text), {
    return (Module.piccoletto_fetches || {})[UTF8ToString(path_text)] || 3;
});

static bool start_it(PlatformFetch* fetch, const char* url)
{
    fetch_js_start(url, fetch->path.c_str(), static_cast<int>(fetch->max_bytes));
    return true;
}

static PlatformFetchState look(PlatformFetch* fetch)
{
    int state = fetch_js_state(fetch->path.c_str());
    if (state == 1)
    {
        return PlatformFetchState::running;
    }
    return state == 2 ? PlatformFetchState::done : PlatformFetchState::failed;
}

static void stop_it(PlatformFetch* fetch, bool wait)
{
    (void)fetch;
    (void)wait;   // (the page goes with it)
}

#elif PICCOLETTO_HTTP

static bool start_it(PlatformFetch* fetch, const char* url)
{
    if (fetch->job == nullptr)
    {
        fetch->job = new NetHttpJob{};
    }
    if (!net_http_job_start(fetch->job, url, fetch->path.c_str(), static_cast<int64_t>(fetch->max_bytes)))
    {
        SDL_Log("Network: %s can't be asked for: %s", url, fetch->job->error);
        net_http_job_finish(fetch->job);
        return false;
    }
    return true;
}

static PlatformFetchState look(PlatformFetch* fetch)
{
    if (net_http_job_state(fetch->job) == NetHttpState::running)
    {
        return PlatformFetchState::running;
    }
    if (net_http_job_finish(fetch->job) == NetHttpState::done)
    {
        return PlatformFetchState::done;
    }
    if (!fetch->dropped)
    {
        SDL_Log("Network: %s didn't come: %s", fetch->job->url.c_str(), fetch->job->error);
    }
    return PlatformFetchState::failed;
}

static void stop_it(PlatformFetch* fetch, bool wait)
{
    if (fetch->job == nullptr)
    {
        return;
    }
    if (fetch->running)
    {
        net_http_job_cancel(fetch->job);
    }
    if (wait)
    {
        net_http_job_finish(fetch->job);
        delete fetch->job;
        fetch->job = nullptr;
    }
}

#else

static bool start_it(PlatformFetch* fetch, const char* url)
{
    (void)fetch;
    SDL_Log("Network: %s can't be asked for: this build has no HTTP", url);
    return false;
}

static PlatformFetchState look(PlatformFetch* fetch)
{
    (void)fetch;
    return PlatformFetchState::failed;
}

static void stop_it(PlatformFetch* fetch, bool wait)
{
    (void)fetch;
    (void)wait;
}

#endif

// --- The same everywhere ----------------------------------------------------

bool platform_fetch_start(PlatformFetch* fetch, const char* url, const char* path, size_t max_bytes)
{
    if (fetch->running)
    {
        return false;
    }
    fetch->path = path;
    fetch->max_bytes = max_bytes;
    fetch->dropped = false;
    fetch->running = start_it(fetch, url);
    return fetch->running;
}

static bool take_file(const char* path, std::vector<uint8_t>* data)
{
    uint8_t* bytes = nullptr;
    size_t size = 0;
    bool read = host_fs_read_file(path, &bytes, &size);
    if (read)
    {
        data->assign(bytes, bytes + size);
        delete[] bytes;
    }
    host_fs_remove_file(path);
    return read;
}

PlatformFetchState platform_fetch_update(PlatformFetch* fetch, std::vector<uint8_t>* data)
{
    data->clear();
    if (!fetch->running)
    {
        return PlatformFetchState::idle;
    }
    PlatformFetchState state = look(fetch);
    if (state == PlatformFetchState::running)
    {
        return fetch->dropped ? PlatformFetchState::idle : state;
    }
    fetch->running = false;
    if (state == PlatformFetchState::done && !take_file(fetch->path.c_str(), data))
    {
        state = PlatformFetchState::failed;
    }
    if (fetch->dropped)
    {
        data->clear();
        return PlatformFetchState::idle;
    }
    return state;
}

void platform_fetch_drop(PlatformFetch* fetch)
{
    if (fetch->running)
    {
        fetch->dropped = true;
        stop_it(fetch, false);
    }
}

void platform_fetch_shutdown(PlatformFetch* fetch)
{
    stop_it(fetch, true);
    fetch->running = false;
}
