// The touch pad's layouts, EDIT LAYOUT and touch_layouts.cfg (touch_pad.h).

#include "touch_pad.h"

#include <SDL3/SDL_log.h>

#include "host_fs.h"

// The layouts as they come (before any file): once, at start.
void touch_pad_init(TouchPad* pad)
{
    pad_layouts_init(&pad->layouts);
}

// The layouts from `settings_folder`/touch_layouts.cfg ("" = nothing is
// saved). Named as piccolo's so a file can go from one app to the other;
// before 2026-11-30 it was layouts.cfg, moved to the new name once (read where
// it is if the move fails).
void touch_pad_load(TouchPad* pad, const char* settings_folder)
{
    pad->path.clear();
    if (settings_folder[0] == '\0')
    {
        return;
    }
    std::string folder = settings_folder;
    pad->path = folder + "/touch_layouts.cfg";
    std::string old_path = folder + "/layouts.cfg";
    if (host_fs_access(pad->path.c_str()) == HostFsAccess::missing && host_fs_exists(old_path.c_str()))
    {
        if (host_fs_rename(old_path.c_str(), pad->path.c_str()))
        {
            SDL_Log("layouts.cfg is touch_layouts.cfg from now on (piccolo's name)");
        }
        else
        {
            pad->path = old_path;
        }
    }
    // There but unreadable (host_fs_access: also a folder that can't be
    // entered) must never look new and be saved over.
    pad->unreadable = host_fs_access(pad->path.c_str()) == HostFsAccess::unreadable ||
                      !settings_file_load(&pad->file, pad->path.c_str());
    pad_layouts_load_file(&pad->layouts, &pad->file);
}

// What EDIT LAYOUT did, written (unless the file was there and unreadable:
// its layouts are not known this run).
void touch_pad_save(TouchPad* pad)
{
    if (pad->path.empty() || pad->unreadable)
    {
        return;
    }
    pad_layouts_save_file(&pad->layouts, &pad->file);
    settings_file_save(&pad->file, pad->path.c_str(), "piccoletto's pad layouts (EDIT LAYOUT)");
}

// EDIT LAYOUT off (DONE, or the screen left while editing): saved.
void touch_pad_edit_end(TouchPad* pad)
{
    pad->editor.active = false;
    touch_pad_save(pad);
}

// The overlays' opacity where EDIT LAYOUT didn't set one (SETTINGS' OVERLAY OPACITY).
void touch_pad_set_opacity(TouchPad* pad, float opacity)
{
    PadLayoutId overlays[2] = {PadLayoutId::remote_overlay_portrait, PadLayoutId::remote_overlay_landscape};
    for (int32_t i = 0; i < 2; i++)
    {
        pad_layout_set_default_alpha(pad_layouts_get(&pad->layouts, overlays[i]), opacity);
    }
}
