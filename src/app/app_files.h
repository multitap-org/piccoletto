#pragma once

// piccoletto's folder and its settings file (settings/piccoletto.cfg; the
// touch pad's is touch_pad.cpp's), and what follows the settings every frame.
// (app_files.cpp; each function's comment is at its definition.)

#include <string>

#include "settings_file.h"

struct App;

struct AppFiles
{
    std::string    root;                 // piccoletto's folder ("" = none: nothing is saved)
    std::string    settings_folder;      // settings/ ("" = nothing is saved)
    std::string    settings_path;     // settings/piccoletto.cfg ("" = nothing is saved)
    SettingsFile   settings_file;
    // A file that is there but could not be read: its defaults this run, and
    // nothing saved over it (piccolo's settings_unreadable); the card says so.
    bool           settings_unreadable = false;
    bool           error_open = false;              // SETTINGS COULD NOT BE READ, until OK
    char           error_files[96] = {};            // "PICCOLETTO.CFG, TOUCH_LAYOUTS.CFG"
    bool           error_identity = false;          // ... and NET_IDENTITY.CFG (its own line: networking is off)
};

// The folder
void find_files(App* app);

// Loading and saving
void save_settings(App* app);
void load_files(App* app);
void find_unreadable_files(App* app);
void tell_identity_unreadable(App* app);

// Following the settings
void apply_settings(App* app);
