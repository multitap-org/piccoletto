// The browser only (CMake adds it for Emscripten): the functions the page
// calls into web_shell.h's bridge. Moved out of ui/web_shell.cpp so that file
// has no platform #if.

#include "web_shell.h"

#include <emscripten/emscripten.h>

extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccoletto_web_command(int32_t command, int32_t a, int32_t b, const char* text)
{
    WebShell* shell = web_shell_attached();
    if (shell == nullptr || !shell->active)
    {
        return 0;
    }
    return web_commands_push(&shell->commands, command, a, b, nullptr, text, false) ? 1 : 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE void piccoletto_web_pad(int32_t bits)
{
    WebShell* shell = web_shell_attached();
    if (shell != nullptr)
    {
        shell->pad_bits = static_cast<uint32_t>(bits);
    }
}

// The page shows its touch pad (1) or hides it (0). Returns 0 before main()
// has started: the page asks again (multitap-pad.js).
extern "C" EMSCRIPTEN_KEEPALIVE int32_t piccoletto_web_pad_show(int32_t on)
{
    WebShell* shell = web_shell_attached();
    if (shell == nullptr)
    {
        return 0;
    }
    shell->pad_shown = on != 0;
    return 1;
}

extern "C" EMSCRIPTEN_KEEPALIVE const char* piccoletto_web_state()
{
    WebShell* shell = web_shell_attached();
    return shell != nullptr ? shell->state_published : "{}";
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
