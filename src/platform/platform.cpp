// The platform-dependent bodies of platform.h: the only file of piccoletto
// that includes <jni.h> and <emscripten/emscripten.h>, and with web_shell_web.cpp
// the only one that spells the platform besides platform.h.

#include "platform.h"

#include "clipboard.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#if defined(SDL_PLATFORM_EMSCRIPTEN)
#include <emscripten/emscripten.h>
#endif
#if defined(SDL_PLATFORM_WINDOWS)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#elif !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_EMSCRIPTEN)
#include <unistd.h>
#endif
#if defined(SDL_PLATFORM_ANDROID)
#include <jni.h>
#endif

void platform_rotate_window(SDL_Window* window)
{
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window, &width, &height);
#if defined(SDL_PLATFORM_ANDROID)
    // SDL only passes SDL_HINT_ORIENTATIONS on to Android when the window's
    // resizable flag changes, hence the toggle.
    const char* other = (width > height) ? "Portrait" : "LandscapeLeft LandscapeRight";
    SDL_SetHint(SDL_HINT_ORIENTATIONS, other);
    SDL_SetWindowResizable(window, false);
    SDL_SetWindowResizable(window, true);
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
    // The browser: the page locks the screen's orientation (phones, and only
    // in full screen; elsewhere the browser says no and nothing turns).
    emscripten_run_script(width > height ? "piccoletto_page_rotate('portrait')" : "piccoletto_page_rotate('landscape')");
#else
    SDL_SetWindowSize(window, height, width);
#endif
}

void platform_share_text(const char* text)
{
#if defined(SDL_PLATFORM_ANDROID)
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env != nullptr && activity != nullptr)
    {
        jclass type = env->GetObjectClass(activity);
        jmethodID method = env->GetMethodID(type, "shareText", "(Ljava/lang/String;)V");
        if (method != nullptr)
        {
            jstring value = env->NewStringUTF(text);
            env->CallVoidMethod(activity, method, value);
            env->DeleteLocalRef(value);
        }
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
            SDL_Log("SEND CODE: the share sheet failed");
        }
        env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
    }
#else
    // The clipboard as piccolo's (frontends-common: SDL's, the browser's own
    // in a page).
    clipboard_set_text(text);
#endif
}

bool platform_page_has_controls()
{
#if defined(SDL_PLATFORM_EMSCRIPTEN)
    const char* search = emscripten_run_script_string("location.search");
    return search == nullptr || std::strstr(search, "ui=app") == nullptr;
#else
    return false;
#endif
}

bool platform_start_link(char* out, size_t capacity)
{
    out[0] = '\0';
#if defined(SDL_PLATFORM_EMSCRIPTEN)
    const char* hash = emscripten_run_script_string("location.hash");
    if (hash == nullptr)
    {
        return false;
    }
    std::snprintf(out, capacity, "%s", hash);
    return true;
#else
    (void)capacity;
    return false;
#endif
}

void platform_clear_start_link()
{
#if defined(SDL_PLATFORM_EMSCRIPTEN)
    emscripten_run_script("history.replaceState(null, '', location.pathname + location.search)");
#endif
}

bool platform_host_name(char* out, size_t capacity)
{
    out[0] = '\0';
#if defined(SDL_PLATFORM_WINDOWS)
    DWORD size = static_cast<DWORD>(capacity);   // in characters, the end included
    if (GetComputerNameA(out, &size) == 0)
    {
        out[0] = '\0';
    }
#elif !defined(SDL_PLATFORM_ANDROID) && !defined(SDL_PLATFORM_EMSCRIPTEN)
    if (gethostname(out, capacity) != 0)
    {
        out[0] = '\0';
    }
    out[capacity - 1] = '\0';   // (cut names aren't ended)
#else
    (void)capacity;   // Android, the browser: no host name worth showing
#endif
    return out[0] != '\0';
}
