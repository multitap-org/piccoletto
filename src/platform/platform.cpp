// The platform-dependent bodies of platform.h: the only file of piccoletto
// that includes <jni.h>, and with platform_web.cpp and web_shell_web.cpp the
// only ones that spell the platform besides platform.h.

#include "platform.h"

#include "app_window.h"
#include "clipboard.h"

#include <cstdio>
#include <cstring>

#include <SDL3/SDL.h>

#if defined(SDL_PLATFORM_EMSCRIPTEN)
#include <emscripten/emscripten.h>
#endif
#if defined(SDL_PLATFORM_ANDROID)
#include <jni.h>
#endif

#if !defined(SDL_PLATFORM_EMSCRIPTEN)
// Android and the desktop turn as piccolo does (frontends-common's
// app_window_rotate). The browser's page locks the screen instead:
// platform_web.cpp.
void platform_rotate_window(SDL_Window* window)
{
    app_window_rotate(window);
}
#endif

void platform_to_background(SDL_Window* window)
{
#if defined(SDL_PLATFORM_ANDROID)
    (void)window;
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env != nullptr && activity != nullptr)
    {
        jclass type = env->GetObjectClass(activity);
        jmethodID method = env->GetMethodID(type, "toBackground", "()V");
        if (method != nullptr)
        {
            env->CallVoidMethod(activity, method);
        }
        if (env->ExceptionCheck())
        {
            env->ExceptionClear();
            SDL_Log("Back: the app couldn't go to the background");
        }
        env->DeleteLocalRef(type);
        env->DeleteLocalRef(activity);
    }
#elif defined(SDL_PLATFORM_EMSCRIPTEN)
    (void)window;   // the page stays: nothing to leave to
#else
    if (!SDL_MinimizeWindow(window))
    {
        SDL_Log("Back: SDL_MinimizeWindow failed: %s", SDL_GetError());
    }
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

bool platform_has_keyboard()
{
#if defined(SDL_PLATFORM_ANDROID)
    JNIEnv* env = static_cast<JNIEnv*>(SDL_GetAndroidJNIEnv());
    jobject activity = static_cast<jobject>(SDL_GetAndroidActivity());
    if (env == nullptr || activity == nullptr)
    {
        return false;
    }
    bool there = false;
    jclass type = env->GetObjectClass(activity);
    jmethodID method = env->GetMethodID(type, "hasKeyboard", "()Z");
    if (method != nullptr)
    {
        there = env->CallBooleanMethod(activity, method) == JNI_TRUE;
    }
    if (env->ExceptionCheck())
    {
        env->ExceptionClear();
        there = false;
    }
    env->DeleteLocalRef(type);
    env->DeleteLocalRef(activity);
    return there;
#else
    return true;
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

bool platform_browser_name(char* out, size_t capacity)
{
    out[0] = '\0';
#if defined(SDL_PLATFORM_EMSCRIPTEN)
    // The order matters: Edge and Opera say Chrome too, Chrome says Safari.
    const char* name = emscripten_run_script_string(
        "(function(u){return /Edg(e|A|iOS)?\\//.test(u)?'EDGE':/OPR\\/|Opera/.test(u)?'OPERA':"
        "/SamsungBrowser/.test(u)?'SAMSUNG INTERNET':/Firefox\\/|FxiOS/.test(u)?'FIREFOX':"
        "/Chrome\\/|CriOS/.test(u)?'CHROME':/Safari\\//.test(u)?'SAFARI':'';})(navigator.userAgent)");
    if (name == nullptr || name[0] == '\0')
    {
        return false;
    }
    std::snprintf(out, capacity, "%s", name);
    return true;
#else
    (void)capacity;
    return false;
#endif
}
