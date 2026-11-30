#pragma once

// piccoletto's folder and the two files it keeps there (settings/piccoletto.cfg,
// settings/layouts.cfg), and what follows the settings every frame.
// (app_files.cpp; each function's comment is at its definition.)

#include "app_includes.h"

struct App;

struct AppFiles
{
    std::string    settings_dir;      // settings/ ("" = nothing is saved)
    std::string    settings_path;     // settings/piccoletto.cfg ("" = nothing is saved)
    std::string    layouts_path;      // settings/layouts.cfg
    SettingsFile   settings_file;
    SettingsFile   layouts_file;
};

// The folder
void find_files(App* app);

// Loading and saving
void save_settings(App* app);
void save_layouts(App* app);
void load_files(App* app);

// Following the settings
void apply_settings(App* app);
