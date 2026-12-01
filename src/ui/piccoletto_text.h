#pragma once

// piccoletto's UI text: the string IDs (Str, generated from strings.txt) and
// the lookup in the current language (frontends-common's localization.h), as
// piccolo's piccolo_text.h. Every text piccoletto's screens show goes
// through here; log messages stay English.

#include <cstdint>

#include "localization.h"
#include "piccoletto_settings.h"
#include "piccoletto_strings.h"   // generated: enum class Str, piccoletto_strings_table()

// Starts `strings` with piccoletto's table, in English. False (logged) if the
// table is broken; the screens then show "?".
bool piccoletto_text_init(Localization* strings);

// The text for `id` in the current language (English when untranslated);
// "" for Str::count, which the network layer uses for "no words"
// (HOSTS_NO_TEXT).
const char* piccoletto_text(const Localization* strings, Str id);

// Loads `language` into `strings` (english, or automatic: English only):
// lang/<code>.po, the user's copy in piccoletto's folder (`root`, may be "")
// winning over the one that comes with piccoletto, next to the program (in
// the APK's assets on Android, embedded in the browser).
void piccoletto_text_load_language(Localization* strings, AppLanguage language, const char* root);

// A shader preset's name as SETTINGS and the quick menu show it: the first,
// no shader, is NONE in the current language; the others are names.
const char* piccoletto_shader_label(const Localization* strings, bool gl, int32_t index);

// A theme's name in the current language ("BLUE"...).
const char* piccoletto_theme_name(const Localization* strings, RetroUiTheme theme);
