#pragma once

// A small file from an https address, without waiting for it: started, then
// asked once a frame until it is done. The desktop and Android use
// frontends-common's net_http on its own thread; the browser its fetch()
// (the page's origin must be allowed by the server). A build without HTTP
// fails at once.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct NetHttpJob;

enum class PlatformFetchState
{
    idle,      // nothing asked, or its answer was taken
    running,
    done,      // `data` has it (told once)
    failed,    // told once
};

struct PlatformFetch
{
    bool        running = false;
    bool        dropped = false;       // nobody wants its answer any more
    std::string path;                  // where it is written before it is read; deleted after
    size_t      max_bytes = 0;
    NetHttpJob* job = nullptr;         // (the browser keeps its own by `path`)
};

// Asks for `url`, `path` being a file of its own to write to. False when it
// can't, one still running included (dropped: until it ends).
bool platform_fetch_start(PlatformFetch* fetch, const char* url, const char* path, size_t max_bytes);
// Once a frame.
PlatformFetchState platform_fetch_update(PlatformFetch* fetch, std::vector<uint8_t>* data);
// Its answer isn't wanted: never waits (keep calling update, or shut it down).
void platform_fetch_drop(PlatformFetch* fetch);
// Quitting: told to stop and waited for.
void platform_fetch_shutdown(PlatformFetch* fetch);
