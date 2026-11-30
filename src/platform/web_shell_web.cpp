// The browser only (CMake adds it for Emscripten): the functions the page
// calls into web_shell.h's bridge. Moved out of ui/web_shell.cpp so that file
// has no platform #if.

#include "web_shell.h"

#include <cstdio>

#include <emscripten/emscripten.h>

extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccoletto_web_command(int32_t command, int32_t a, int32_t b, const char* text)
{
    WebShell* shell = web_shell_attached();
    if (shell == nullptr || !shell->active || shell->count >= WEB_SHELL_QUEUE)
    {
        return 0;
    }
    WebShellCommand* item = &shell->queue[shell->count];
    *item = WebShellCommand{};
    item->command = static_cast<WebCommand>(command);
    item->a = a;
    item->b = b;
    std::snprintf(item->text, sizeof(item->text), "%s", text != nullptr ? text : "");
    shell->count++;
    return 1;
}

extern "C" EMSCRIPTEN_KEEPALIVE void piccoletto_web_pad(int32_t bits)
{
    WebShell* shell = web_shell_attached();
    if (shell != nullptr)
    {
        shell->pad_bits = static_cast<uint32_t>(bits);
    }
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* piccoletto_web_state()
{
    WebShell* shell = web_shell_attached();
    return shell != nullptr ? shell->published : "{}";
}

// 1: the page has the controls; 0: it doesn't (?ui=app); -1: main() hasn't
// started yet (ask again).
extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccoletto_web_active()
{
    WebShell* shell = web_shell_attached();
    if (shell == nullptr)
    {
        return -1;
    }
    return shell->active ? 1 : 0;
}
