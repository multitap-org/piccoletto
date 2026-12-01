#pragma once

// piccoletto's folder and the two files it keeps there (settings/piccoletto.cfg,
// settings/touch_layouts.cfg), and what follows the settings every frame.
// (app_files.cpp; each function's comment is at its definition.)

#include "app_includes.h"

struct App;

struct AppFiles
{
    std::string    settings_folder;      // settings/ ("" = nothing is saved)
    std::string    settings_path;     // settings/piccoletto.cfg ("" = nothing is saved)
    std::string    touch_layouts_path;      // settings/touch_layouts.cfg (piccolo's name)
    SettingsFile   settings_file;
    SettingsFile   touch_layouts_file;
    // A file that is there but could not be read: its defaults this run, and
    // nothing saved over it (piccolo's settings_unreadable); the card says so.
    bool           settings_unreadable = false;
    bool           touch_layouts_unreadable = false;
    bool           error_open = false;              // SETTINGS COULD NOT BE READ, until OK
    char           error_files[96] = {};            // "PICCOLETTO.CFG, TOUCH_LAYOUTS.CFG"
};

// The folder
void find_files(App* app);

// Loading and saving
void save_settings(App* app);
void save_layouts(App* app);
void load_files(App* app);
void find_unreadable_files(App* app);

// Following the settings
void apply_settings(App* app);
