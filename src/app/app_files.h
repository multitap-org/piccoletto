#pragma once

// piccoletto's folder and the two files it keeps there (settings/piccoletto.cfg,
// settings/layouts.cfg), and what follows the settings every frame.
// (app_files.cpp; each function's comment is at its definition.)

#include "app.h"

// The folder
void find_files(App* app);

// Loading and saving
void save_settings(App* app);
void save_layouts(App* app);
void load_files(App* app);

// Following the settings
void apply_settings(App* app);
