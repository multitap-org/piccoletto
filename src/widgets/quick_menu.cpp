// The quick menu over GAMEPAD and REMOTE PLAY (quick_menu.h): its arrow, its
// sidebar and what was picked in it.

#include "quick_menu.h"

#include <cmath>
#include <cstdio>

#include <SDL3/SDL_timer.h>

#include "key_text.h"
#include "piccoletto_text.h"
#include "picture_settings.h"
#include "pixel_font_imgui.h"
#include "setting_rows.h"   // setting_list_step
#include "shader_presets.h"

// Retro pixels (2 dp each on a phone), piccolo's sidebar's.
constexpr float MENU_MARGIN    = 8.0f;     // the list from the panel's edges
constexpr float ROW            = TOUCH_ROW_ONE_LINE;
constexpr float ROW_GAP        = TOUCH_UI_GAP;
constexpr float SECTION_GAP    = 8.0f;     // above the list, around the picture's controls
constexpr float LABEL_HEIGHT   = 8.0f;

constexpr float    ARROW_SIZE   = 22.0f;   // 44 dp
constexpr float    ARROW_MARGIN = 4.0f;
constexpr uint32_t ARROW_FACE   = 0x73101828u;   // see-through over the game

const char* nav_request_name(NavRequest action)
{
    switch (action)
    {
        case NavRequest::none:        return "NONE";
        case NavRequest::home:        return "HOME";
        case NavRequest::menu:        return "MENU";
        case NavRequest::settings:    return "SETTINGS";
        case NavRequest::rotate:      return "ROTATE";
        case NavRequest::pair:        return "PAIR A DEVICE";
        case NavRequest::gamepad:     return "GAMEPAD";
        case NavRequest::remote_play: return "REMOTE PLAY";
        case NavRequest::devices:     return "DEVICES";
        case NavRequest::edit_layout: return "EDIT LAYOUT";
        case NavRequest::edit_done:   return "EDIT LAYOUT DONE";
        case NavRequest::touch_controls: return "TOUCH CONTROLS";
        case NavRequest::hud:         return "HUD";
        case NavRequest::fold_squares: return "FOLD THE SQUARES";
        case NavRequest::measure:     return "MEASURE";
        case NavRequest::go_headless: return "HEADLESS MODE";
        case NavRequest::play_on_host: return "PLAY ON THE HOST";
        case NavRequest::pause:       return "PAUSE";
        case NavRequest::start_console: return "START CONSOLE";
        case NavRequest::rooms:       return "PUBLIC GAME ROOMS";
        case NavRequest::debug:       return "DEBUG";
        default:                     return "?";
    }
}

void quick_menu_open(QuickMenu* menu)
{
    touch_sidebar_open(&menu->sidebar, SDL_GetTicks());
    menu->scroll = 0.0f;
    menu->drag = TouchDrag{};
}

bool quick_menu_arrow(const TouchUi* ui)
{
    float x = touch_ui_width(ui) - ARROW_MARGIN - ARROW_SIZE;
    touch_ui_rect(ui, x, ARROW_MARGIN, ARROW_SIZE, ARROW_SIZE, ARROW_FACE);
    return touch_ui_button(ui, "##quick_menu_arrow", x, ARROW_MARGIN, ARROW_SIZE, ARROW_SIZE, PIXEL_FONT_UTF8_ARROW_LEFT,
                           TouchButton::plain, TouchText::normal);
}

// A label over a control; returns the y under it.
static float label(const TouchUi* ui, float x, float y, const char* text)
{
    touch_ui_text(ui, x + 1.0f, y, text, ui->palette.text_disabled, TouchText::normal);
    return y + LABEL_HEIGHT;
}

// The host it's on, its lamp lit while the link is up: the list's first line.
static float host_line(const TouchUi* ui, float x, float y, const QuickMenuState* input)
{
    const RetroUiPalette* palette = &ui->palette;
    float text_y = touch_ui_centered_text_y(ui, y, ROW, TouchText::normal);
    touch_ui_lamp(ui, x + 1.0f, text_y, input->online ? TOUCH_UI_LAMP_ONLINE : palette->text_disabled);
    touch_ui_text(ui, x + 1.0f + TOUCH_UI_LAMP + 5.0f, text_y, input->host, palette->text_highlight, TouchText::normal);
    return y + ROW + ROW_GAP;
}

// One of its plain items, a card like piccolo's sidebar items: true when tapped.
static bool item_row(const TouchUi* ui, const char* id, const char* label, float x, float y, float width)
{
    TouchRow row;
    row.name = label;
    return touch_ui_row(ui, id, x, y, width, ROW, &row) == TouchRowTap::row;
}

NavRequest quick_menu_draw(QuickMenu* menu, const TouchUi* ui, const Localization* strings, const QuickMenuState* input,
                           const PiccolettoSettings* settings, SettingsChange* change)
{
    const RetroUiPalette* palette = &ui->palette;
    float height = touch_ui_height(ui);
    bool landscape = touch_ui_width(ui) > height;
    NavRequest picked = NavRequest::none;

    // It slides in from the right over the dimmed screen (a tap there closes it).
    float left = 0.0f;
    float menu_width = 0.0f;
    if (touch_sidebar_begin(ui, "##quick_menu", &menu->sidebar, SDL_GetTicks(), &left, &menu_width))
    {
        picked = NavRequest::menu;
    }
    if (touch_sidebar_header(ui, left, menu_width, piccoletto_text(strings, Str::home_menu), false) == TouchSidebarTap::close)
    {
        picked = NavRequest::menu;
    }

    // The list under the header, scrolled by a finger's drag (landscape has
    // only 195 retro pixels) and by the gamepad's focus.
    float top = touch_sidebar_top(ui);
    float list_height = height - top;
    float x = left + MENU_MARGIN;
    float inner = menu_width - 2.0f * MENU_MARGIN;
    touch_ui_push_clip(ui, left, top, menu_width, list_height);
    TouchFocus focus;
    TouchUi list_ui = *ui;
    list_ui.focus = &focus;
    const TouchUi* list = &list_ui;
    float y = top - menu->scroll;

    y = host_line(list, x, y, input);

    // The other mode, the main action.
    bool in_remote_play = input->current == Screen::remote_play;
    if (input->other_mode)
    {
        if (touch_ui_button(list, "##quick_switch", x, y, inner, ROW, piccoletto_text(strings, in_remote_play ? Str::cap_gamepad : Str::cap_remote_play),
                            TouchButton::primary, TouchText::normal))
        {
            picked = in_remote_play ? NavRequest::gamepad : NavRequest::remote_play;
        }
        y += ROW + ROW_GAP;
    }

    // REMOTE PLAY's picture: the shader (◀ / ▶ step through the presets) and the pacing.
    if (in_remote_play)
    {
        y += SECTION_GAP - ROW_GAP;
        y = label(list, x, y, piccoletto_text(strings, Str::quick_shader));
        const char* shader = piccoletto_shader_label(strings, settings->shader_gl, settings->shader);
        int32_t step = touch_ui_stepper(list, "##quick_shader", shader, x, y, inner, ROW, TouchStep::list);
        if (step != 0)
        {
            int32_t count = shader_preset_count(settings->shader_gl);
            change->next.shader = (settings->shader + count + step) % count;
            change->changed = true;
            menu->settings_changed = true;
        }
        y += ROW + ROW_GAP;

        // The picture (frontends-common's picture_settings.h, named as in
        // piccolo): SCALING, MAX OFFSCREEN only while SCALING is INTEGER
        // (AUTO), FILTER, COLOR PROFILE.
        y = label(list, x, y, piccoletto_text(strings, Str::quick_scaling));
        int32_t scaling = touch_ui_stepper(list, "##quick_scaling", piccoletto_scaling_label(strings, settings->scaling), x, y, inner,
                                           ROW, TouchStep::list);
        if (scaling != 0)
        {
            change->next.scaling = setting_list_step(settings->scaling, scaling, PICTURE_SCALING_COUNT);
            change->changed = true;
            menu->settings_changed = true;
        }
        y += ROW + ROW_GAP;
        if (picture_scaling(settings->scaling) == ViewportScaling::automatic)
        {
            y = label(list, x, y, piccoletto_text(strings, Str::settings_max_offscreen));
            char offscreen[16];
            piccoletto_offscreen_label(settings->max_offscreen, offscreen, sizeof(offscreen));
            int32_t offscreen_step = touch_ui_stepper(list, "##quick_max_offscreen", offscreen, x, y, inner, ROW);
            if (offscreen_step != 0)
            {
                change->next.max_offscreen = piccoletto_settings_step_offscreen(settings->max_offscreen, offscreen_step);
                change->changed = true;
                menu->settings_changed = true;
            }
            y += ROW + ROW_GAP;
        }

        // A shader preset replaces the filter: FILTER is grey then and a line
        // says why; its value stays and counts again with no preset.
        bool replaced = settings->shader != 0;
        TouchUi filter_ui = *list;
        if (replaced)
        {
            filter_ui.palette.field_text = filter_ui.palette.text_disabled;
            filter_ui.palette.button_text = filter_ui.palette.text_disabled;
            filter_ui.palette.button_idle_text = filter_ui.palette.text_disabled;
        }
        y = label(list, x, y, piccoletto_text(strings, Str::quick_filter));
        int32_t filter = touch_ui_stepper(&filter_ui, "##quick_filter", piccoletto_filter_label(strings, settings->filter), x, y, inner,
                                          ROW, TouchStep::list);
        if (filter != 0)
        {
            change->next.filter = setting_list_step(settings->filter, filter, PICTURE_FILTER_COUNT);
            change->changed = true;
            menu->settings_changed = true;
        }
        y += ROW + ROW_GAP;
        if (replaced)
        {
            y += touch_ui_text_wrapped(list, x + 1.0f, y, inner - 1.0f, piccoletto_text(strings, Str::shader_replaces_filter),
                                       palette->text_disabled, TouchText::normal) +
                 ROW_GAP;
        }

        y = label(list, x, y, piccoletto_text(strings, Str::quick_color_profile));
        int32_t profile = touch_ui_stepper(list, "##quick_color_profile", piccoletto_color_profile_label(strings, settings->color_profile),
                                           x, y, inner, ROW, TouchStep::list);
        if (profile != 0)
        {
            change->next.color_profile = setting_list_step(settings->color_profile, profile, PICTURE_COLOR_PROFILE_COUNT);
            change->changed = true;
            menu->settings_changed = true;
        }
        y += ROW + ROW_GAP;

        y = label(list, x, y, piccoletto_text(strings, Str::quick_pacing));
        const char* const PACINGS[] = {piccoletto_text(strings, Str::pacing_latency), piccoletto_text(strings, Str::pacing_balanced),
                                       piccoletto_text(strings, Str::pacing_smooth)};
        int32_t pacing = touch_ui_choices(list, "##quick_pacing", PACINGS, 3, static_cast<int32_t>(settings->pacing), x, y, inner,
                                          ROW);
        if (pacing >= 0)
        {
            change->next.pacing = static_cast<StreamPacing>(pacing);
            change->changed = true;
            menu->settings_changed = true;
        }
        y += ROW + ROW_GAP;

        // The HUD card's level, SETTINGS' own, so a gamepad reaches them all (Andrés, 2027-01-01).
        y = label(list, x, y, piccoletto_text(strings, Str::quick_statistics));
        int32_t statistics = touch_ui_stepper(list, "##quick_statistics", piccoletto_statistics_label(strings, settings->statistics),
                                              x, y, inner, ROW, TouchStep::list);
        if (statistics != 0)
        {
            piccoletto_settings_set_statistics(&change->next, setting_list_step(settings->statistics, statistics, STATISTICS_COUNT));
            change->changed = true;
            menu->settings_changed = true;
        }
        y += ROW + SECTION_GAP;
    }

    // The rest: two columns in landscape (less to scroll on 195 retro pixels), one in portrait.
    const char* labels[8] = {};
    NavRequest actions[8] = {};
    int32_t count = 0;
    char start_console[80];
    if (input->start_console != nullptr && input->start_console[0] != '\0')
    {
        std::snprintf(start_console, sizeof(start_console), "\xE2\x96\xB6 %s", input->start_console);   // ▶ GBA 2
        labels[count] = start_console;
        actions[count++] = NavRequest::start_console;
    }
    if (input->pause)
    {
        labels[count] = piccoletto_text(strings, input->paused ? Str::quick_resume : Str::quick_pause);
        actions[count++] = NavRequest::pause;
    }
    labels[count] = piccoletto_text(strings, Str::quick_edit_layout);
    actions[count++] = NavRequest::edit_layout;
    char play_on[48];
    if (input->headless == HeadlessItem::go)
    {
        labels[count] = piccoletto_text(strings, Str::quick_go_headless);
        actions[count++] = NavRequest::go_headless;
    }
    else if (input->headless == HeadlessItem::give_back)
    {
        std::snprintf(play_on, sizeof(play_on), piccoletto_text(strings, Str::quick_play_on), input->host);
        labels[count] = play_on;
        actions[count++] = NavRequest::play_on_host;
    }
    if (input->devices)
    {
        labels[count] = piccoletto_text(strings, Str::quick_devices);
        actions[count++] = NavRequest::devices;
    }
    if (input->touch_toggle)
    {
        Str touch = landscape ? (input->touch_shown ? Str::quick_hide_touch : Str::quick_show_touch)
                              : (input->touch_shown ? Str::quick_hide_touch_controls : Str::quick_show_touch_controls);
        labels[count] = piccoletto_text(strings, touch);
        actions[count++] = NavRequest::touch_controls;
    }
    labels[count] = piccoletto_text(strings, Str::quick_rotate);
    actions[count++] = NavRequest::rotate;
    int32_t columns = landscape ? 2 : 1;
    float column_width = std::floor((inner - static_cast<float>(columns - 1) * ROW_GAP) / static_cast<float>(columns));
    for (int32_t i = 0; i < count; i++)
    {
        char id[32];
        std::snprintf(id, sizeof(id), "##quick_item%d", static_cast<int>(i));
        float item_x = x + static_cast<float>(i % columns) * (column_width + ROW_GAP);
        float item_y = y + static_cast<float>(i / columns) * (ROW + ROW_GAP);
        if (item_row(list, id, labels[i], item_x, item_y, column_width))
        {
            picked = actions[i];
        }
    }
    y += static_cast<float>((count + columns - 1) / columns) * (ROW + ROW_GAP);
    if (touch_ui_button(list, "##quick_leave", x, y, inner, ROW, piccoletto_text(strings, Str::quick_leave), TouchButton::ghost, TouchText::normal))
    {
        picked = NavRequest::home;
    }
    y += ROW + ROW_GAP;

    // How it opens and closes, at the bottom when the list leaves room.
    float hint_y = height - MENU_MARGIN - touch_ui_text_height(ui, TouchText::normal);
    if (hint_y > y)
    {
        char start[16] = {};
        char close[16] = {};
        char hint[96] = {};
        key_text_mark(start, sizeof(start), "START");
        key_text_mark(close, sizeof(close), "B");
        std::snprintf(hint, sizeof(hint), piccoletto_text(strings, Str::quick_hint), start, close);
        touch_ui_text(ui, x + 1.0f, hint_y, hint, palette->text_disabled, TouchText::normal);
    }

    float content = y + menu->scroll - top + MENU_MARGIN;
    touch_ui_keep_focus_in_view(&focus, top, list_height, &menu->scroll);
    touch_ui_drag_scroll(ui, &menu->drag, left, top, menu_width, list_height, content, &menu->scroll);
    touch_ui_pop_clip();
    touch_sidebar_end();
    return picked;
}
