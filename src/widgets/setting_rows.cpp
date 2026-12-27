// The rows SETTINGS and FIRST START share (setting_rows.h).

#include "setting_rows.h"

#include <cmath>

#include "imgui.h"

#include "pixel_font_imgui.h"
#include "retro_ui_controls.h"

float setting_label(const TouchUi* ui, float x, float y, const char* text)
{
    touch_ui_text(ui, x + 2.0f, y, text, ui->palette.text_disabled, TouchText::normal);
    return y + SETTING_LABEL_HEIGHT;
}

float setting_hint(const TouchUi* ui, float x, float y, float width, const char* text)
{
    float height = touch_ui_text_wrapped(ui, x + 2.0f, y + 3.0f, width - 2.0f, text, ui->palette.text_disabled, TouchText::normal);
    float used = height + 3.0f;
    return y + (used > SETTING_HINT_HEIGHT ? used : SETTING_HINT_HEIGHT);
}

// The keys' focus on the control just drawn, for a list that keeps it in view.
static void follow_focus(const TouchUi* ui, float y)
{
    if (ui->focus != nullptr && ImGui::IsItemFocused())
    {
        ui->focus->has = true;
        ui->focus->y = y;
        ui->focus->height = SETTING_CONTROL;
    }
}

bool setting_text_field(const TouchUi* ui, const char* id, char* text, size_t size, const SettingTextField* options, float x,
                        float y, float width, bool* entered)
{
    const RetroUiPalette* palette = &ui->palette;
    touch_ui_rect(ui, x, y, width, SETTING_CONTROL, palette->field_face);
    float scale = static_cast<float>(ui->scale);
    float text_y = touch_ui_centered_text_y(ui, y, SETTING_CONTROL, TouchText::normal);
    ImGui::SetCursorScreenPos(ImVec2(std::floor((x + 6.0f) * scale), std::floor(text_y * scale)));
    ImGui::PushFont(ui->font, touch_ui_imgui_font_size(ui, TouchText::normal));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, retro_ui_color_vec4(palette->text_disabled));   // the hint
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
    ImGui::SetNextItemWidth(std::floor((width - 12.0f) * scale));
    if (options->focus)
    {
        ImGui::SetKeyboardFocusHere();
    }
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_CallbackEdit;
    flags |= options->capitals ? ImGuiInputTextFlags_CharsUppercase : ImGuiInputTextFlags_None;
    flags |= options->select_all ? ImGuiInputTextFlags_AutoSelectAll : ImGuiInputTextFlags_None;
    // (Dear ImGui only takes a void*; the limit isn't changed through it.)
    void* limit = const_cast<uint32_t*>(&options->max_characters);
    bool changed = ImGui::InputTextWithHint(id, options->hint, text, size, flags, retro_ui_max_characters_callback, limit);
    if (entered != nullptr)
    {
        *entered = ImGui::IsItemDeactivated() &&
                   (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false));
    }
    follow_focus(ui, y);
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    ImGui::PopFont();
    return changed;
}

bool setting_list_field(const TouchUi* ui, const char* id, const char* value, float x, float y, float width)
{
    const RetroUiPalette* palette = &ui->palette;
    bool held = false;
    bool tapped = touch_ui_area(ui, id, x, y, width, SETTING_CONTROL, &held, TouchNav::reachable);
    follow_focus(ui, y);
    touch_ui_rect(ui, x, y, width, SETTING_CONTROL, held ? palette->highlight : palette->field_face);
    float text_y = touch_ui_centered_text_y(ui, y, SETTING_CONTROL, TouchText::normal);
    touch_ui_text(ui, x + 6.0f, text_y, value, palette->field_text, TouchText::normal);
    float arrow_width = touch_ui_text_width(ui, PIXEL_FONT_UTF8_ARROW_DOWN, TouchText::normal);
    touch_ui_text(ui, x + width - 8.0f - arrow_width, text_y, PIXEL_FONT_UTF8_ARROW_DOWN, palette->field_text,
                  TouchText::normal);
    return tapped;
}

uint32_t setting_list_step(uint32_t current, int32_t step, uint32_t count)
{
    if (count == 0)
    {
        return 0;
    }
    current = current < count ? current : 0;
    if (step < 0)
    {
        return current == 0 ? count - 1 : current - 1;
    }
    return step > 0 ? (current + 1) % count : current;
}
