// The touch pad's layouts, EDIT LAYOUT and touch_layouts.cfg (touch_pad.h).

#include "touch_pad.h"

#include <SDL3/SDL_log.h>

#include "host_fs.h"
#include "piccoletto_text.h"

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
    hud_squares_load(&pad->squares, &pad->file);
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
    hud_squares_save(&pad->squares, &pad->file);
    settings_file_save(&pad->file, pad->path.c_str(), "piccoletto's pad layouts (EDIT LAYOUT)");
}

// EDIT LAYOUT off (DONE, or the screen left while editing): saved.
void touch_pad_edit_end(TouchPad* pad)
{
    pad->editor.active = false;
    touch_pad_save(pad);
}

// EDIT LAYOUT's words, in the app's language (piccolo's onscreen_pad_state).
void touch_pad_set_words(TouchPad* pad, const Localization* strings)
{
    PadEditorText* words = &pad->editor.text;
    words->title = piccoletto_text(strings, Str::quick_edit_layout);
    words->elements = piccoletto_text(strings, Str::pad_edit_elements);
    words->pixel = piccoletto_text(strings, Str::pad_edit_pixel);
    words->current = piccoletto_text(strings, Str::pad_edit_current);
    words->common = piccoletto_text(strings, Str::pad_edit_common);
    words->size = piccoletto_text(strings, Str::pad_edit_size);
    words->show = piccoletto_text(strings, Str::pad_edit_show);
    words->fill = piccoletto_text(strings, Str::pad_edit_fill);
    words->border = piccoletto_text(strings, Str::pad_edit_border);
    words->labels = piccoletto_text(strings, Str::pad_edit_labels);
    words->background = piccoletto_text(strings, Str::pad_edit_background);
    words->rounding = piccoletto_text(strings, Str::pad_edit_rounding);
    words->smooth = piccoletto_text(strings, Str::pad_edit_smooth);
    words->snap = piccoletto_text(strings, Str::pad_edit_snap);
    words->reset = piccoletto_text(strings, Str::pad_edit_reset);
    words->remove = piccoletto_text(strings, Str::pad_edit_delete);
    words->block = piccoletto_text(strings, Str::pad_edit_squares);
    words->done = piccoletto_text(strings, Str::common_done);
    // In PadGroup's order.
    const Str GROUPS[PAD_GROUP_COUNT] = {Str::pad_edit_group_left_shoulders, Str::pad_edit_group_right_shoulders,
                                         Str::pad_edit_group_dpad,           Str::pad_edit_group_face,
                                         Str::pad_edit_group_center,         Str::pad_edit_group_left_stick,
                                         Str::pad_edit_group_right_stick};
    for (int32_t g = 0; g < PAD_GROUP_COUNT; g++)
    {
        words->groups[g] = piccoletto_text(strings, GROUPS[g]);
    }
}

// The opacities (SETTINGS' FILL / BORDER / LABEL / BACKGROUND OPACITY) for
// every layout, upright or sideways, as piccolo's onscreen_pad: retroui's
// PadLook, the theme's pad colors at these levels. EDIT LAYOUT's sliders
// change pad->look (editor.look_changed says so; the app keeps it). `buttons`:
// the squares' look, the same way (editor.buttons_changed).
void touch_pad_set_look(TouchPad* pad, const PadLook* look, const PadButtonsLook* buttons)
{
    pad->look = *look;
    pad->buttons = *buttons;
    pad->squares.size = buttons->size;
    pad->editor.buttons = &pad->buttons;
    pad->look.rounding = pad->layouts.rounding;
    pad->editor.look = &pad->look;
    pad->editor.rounding = pad->layouts.rounding;
    for (int32_t i = 0; i < PAD_LAYOUT_COUNT; i++)
    {
        pad->layouts.layouts[i].look = &pad->look;
    }
}

// EDIT LAYOUT's RESET: every layout's first places, and the squares' (the looks are the app's settings).
void touch_pad_reset(TouchPad* pad)
{
    for (int32_t i = 0; i < PAD_LAYOUT_COUNT; i++)
    {
        pad_layout_reset(&pad->layouts.layouts[i]);
    }
    for (int32_t g = 0; g < PAD_GROUP_COUNT; g++)
    {
        pad->layouts.rounding[g] = 0.0f;
    }
    hud_squares_reset(&pad->squares);
    pad_editor_unpick(&pad->editor);
}

// The space the picture leaves empty while the pad shows: the theme's
// pad_background at the look's BACKGROUND opacity over black (piccolo's
// draw_empty_space).
uint32_t touch_pad_background_color(const RetroUiPalette* palette, const PadLook* look)
{
    uint32_t background = palette->pad_background;
    float alpha = look != nullptr ? look->background : PadLook{}.background;
    uint32_t red = static_cast<uint32_t>(static_cast<float>((background >> 16) & 0xFFu) * alpha + 0.5f);
    uint32_t green = static_cast<uint32_t>(static_cast<float>((background >> 8) & 0xFFu) * alpha + 0.5f);
    uint32_t blue = static_cast<uint32_t>(static_cast<float>(background & 0xFFu) * alpha + 0.5f);
    return 0xFF000000u | (red << 16) | (green << 8) | blue;
}
