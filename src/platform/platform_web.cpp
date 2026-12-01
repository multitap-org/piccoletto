// The browser only (CMake adds it for Emscripten): platform.h's bodies that
// only the page has.

#include "platform.h"

#include <SDL3/SDL.h>

#include <emscripten/emscripten.h>

// ROTATE in the browser: piccolo's way (swapping the window's size, which
// frontends-common's app_window_rotate does) would only reshape the canvas
// inside a page that doesn't turn. The page locks the screen's orientation
// instead (piccoletto-page.js: phones, and only in full screen; elsewhere the
// browser says no and nothing turns).
void platform_rotate_window(SDL_Window* window)
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window, &width, &height);
    emscripten_run_script(width > height ? "piccoletto_page_rotate('portrait')" : "piccoletto_page_rotate('landscape')");
}
