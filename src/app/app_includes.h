#pragma once

// What every app_*.h builds on: the libraries' headers and piccoletto's own
// modules. (app.h has App itself.)

#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"

#include "app_loop.h"
#include "app_paths.h"
#include "piccoletto_settings.h"
#include "app_assets.h"
#include "app_icon.h"
#include "app_shell.h"
#include "app_storage.h"
#include "ports_widget.h"
#include "gamepad_screen.h"
#include "haptics.h"
#include "input_hold.h"
#include "home_screen.h"
#include "hosts.h"
#include "host_fs.h"
#include "build_target.h"
#include "net_build.h"
#include "quick_menu.h"
#include "pad_editor.h"
#include "pad_layouts.h"
#include "touch_pad.h"
#include "pair_screen.h"
#include "piccoletto_version.h"
#include "pixel_font.h"
#include "pixel_font_imgui.h"
#include "real_gamepad.h"
#include "retropad.h"
#include "remote_play_screen.h"
#include "retro_ui.h"
#include "screens.h"
#include "settings_file.h"
#include "settings_screen.h"
#include "shader_check.h"
#include "shader_check_view.h"
#include "shader_presets.h"
#include "stream_view.h"
#include "touch_fingers.h"
#include "touch_ui.h"
#include "web_shell.h"
