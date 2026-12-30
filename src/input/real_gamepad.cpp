// The gamepads connected to the phone, as one RetroPad, and the keyboard as
// a pad (real_gamepad.h says which devices count and how they are mapped).

#include "real_gamepad.h"

#include <SDL3/SDL.h>

#include "input_bindings.h"
#include "input_sdl.h"
#include "retropad.h"

// A trigger counts as pressed past half way; the sticks go to the host as they are.
constexpr float TRIGGER_THRESHOLD = 0.5f;

static void add(RealGamepad* pads, SDL_JoystickID id)
{
    if (pads->count >= REAL_GAMEPAD_MAX)
    {
        return;
    }
    for (int32_t i = 0; i < pads->count; i++)
    {
        if (pads->instance[i] == id)
        {
            return;
        }
    }
    // Only a real gamepad, by piccolo's router's tests (frontends-common).
    SDL_Gamepad* gamepad = input_sdl_open_real_gamepad(id);
    if (gamepad == nullptr)
    {
        return;
    }
    pads->open[pads->count] = gamepad;
    pads->instance[pads->count] = id;
    pads->count++;
    pads->changed = true;
    SDL_Log("Gamepad connected: %s (vendor %04x product %04x, type %d, sticks %d)", SDL_GetGamepadName(gamepad),
            static_cast<unsigned>(SDL_GetGamepadVendor(gamepad)), static_cast<unsigned>(SDL_GetGamepadProduct(gamepad)),
            static_cast<int>(SDL_GetGamepadType(gamepad)), SDL_GamepadHasAxis(gamepad, SDL_GAMEPAD_AXIS_LEFTX) ? 1 : 0);
}

// A removed pad's seat is free: SDL sent no ADDED event for a pad that
// arrived while the four were taken, so the connected ones are looked at now
// and the first that isn't open and passes add's filter takes the seat.
static void fill_free_seats(RealGamepad* pads, SDL_JoystickID removed)
{
    int32_t connected = 0;
    SDL_JoystickID* ids = SDL_GetGamepads(&connected);
    if (ids == nullptr)
    {
        return;
    }
    for (int32_t i = 0; i < connected && pads->count < REAL_GAMEPAD_MAX; i++)
    {
        if (ids[i] != removed)
        {
            add(pads, ids[i]);   // (does nothing for one already open)
        }
    }
    SDL_free(ids);
}

static void remove(RealGamepad* pads, SDL_JoystickID id)
{
    for (int32_t i = 0; i < pads->count; i++)
    {
        if (pads->instance[i] != id)
        {
            continue;
        }
        SDL_Log("Gamepad disconnected: %s", SDL_GetGamepadName(pads->open[i]));
        SDL_CloseGamepad(pads->open[i]);
        for (int32_t j = i + 1; j < pads->count; j++)
        {
            pads->open[j - 1] = pads->open[j];
            pads->instance[j - 1] = pads->instance[j];
        }
        pads->count--;
        pads->changed = true;
        fill_free_seats(pads, id);
        return;
    }
}

void real_gamepad_event(RealGamepad* pads, const SDL_Event* event)
{
    if (event->type == SDL_EVENT_GAMEPAD_ADDED)
    {
        add(pads, event->gdevice.which);
    }
    else if (event->type == SDL_EVENT_GAMEPAD_REMOVED)
    {
        remove(pads, event->gdevice.which);
    }
}

static float axis(SDL_Gamepad* gamepad, SDL_GamepadAxis which)
{
    return static_cast<float>(SDL_GetGamepadAxis(gamepad, which)) / 32767.0f;
}

// The value farther from rest of the two.
static float stronger(float a, float b)
{
    return SDL_fabsf(b) > SDL_fabsf(a) ? b : a;
}

void real_gamepad_update(RealGamepad* pads)
{
    uint32_t before = pads->buttons;
    pads->buttons = 0;
    pads->left_x = 0.0f;
    pads->left_y = 0.0f;
    pads->right_x = 0.0f;
    pads->right_y = 0.0f;
    pads->left_trigger = 0.0f;
    pads->right_trigger = 0.0f;
    for (int32_t i = 0; i < pads->count; i++)
    {
        SDL_Gamepad* gamepad = pads->open[i];
        for (int32_t b = 0; b < SDL_GAMEPAD_BUTTON_COUNT && b < 32; b++)
        {
            if (SDL_GetGamepadButton(gamepad, static_cast<SDL_GamepadButton>(b)))
            {
                pads->buttons |= 1u << static_cast<uint32_t>(b);
            }
        }
        pads->left_x = stronger(pads->left_x, axis(gamepad, SDL_GAMEPAD_AXIS_LEFTX));
        pads->left_y = stronger(pads->left_y, axis(gamepad, SDL_GAMEPAD_AXIS_LEFTY));
        pads->right_x = stronger(pads->right_x, axis(gamepad, SDL_GAMEPAD_AXIS_RIGHTX));
        pads->right_y = stronger(pads->right_y, axis(gamepad, SDL_GAMEPAD_AXIS_RIGHTY));
        pads->left_trigger = SDL_max(pads->left_trigger, axis(gamepad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
        pads->right_trigger = SDL_max(pads->right_trigger, axis(gamepad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
    }
    pads->pressed = pads->buttons & ~before;
}

bool real_gamepad_held(const RealGamepad* pads, int32_t button)
{
    return button >= 0 && button < 32 && (pads->buttons & (1u << static_cast<uint32_t>(button))) != 0;
}

bool real_gamepad_pressed(const RealGamepad* pads, int32_t button)
{
    return button >= 0 && button < 32 && (pads->pressed & (1u << static_cast<uint32_t>(button))) != 0;
}

void real_gamepad_close(RealGamepad* pads)
{
    for (int32_t i = 0; i < pads->count; i++)
    {
        SDL_CloseGamepad(pads->open[i]);
        pads->open[i] = nullptr;
    }
    pads->count = 0;
}

bool real_gamepad_connected(const RealGamepad* pads)
{
    return pads->count > 0;
}

void real_gamepad_accept_label(const RealGamepad* pads, char* out, size_t size)
{
    // PlayStation's shapes as the pixel font draws them (piccolo's BUTTON_NAME_*).
    const char* label = "A";
    if (pads->count > 0 && pads->open[0] != nullptr)
    {
        switch (SDL_GetGamepadButtonLabel(pads->open[0], SDL_GAMEPAD_BUTTON_SOUTH))
        {
            case SDL_GAMEPAD_BUTTON_LABEL_B:        label = "B"; break;
            case SDL_GAMEPAD_BUTTON_LABEL_X:        label = "X"; break;
            case SDL_GAMEPAD_BUTTON_LABEL_Y:        label = "Y"; break;
            case SDL_GAMEPAD_BUTTON_LABEL_CROSS:    label = "\xE2\x9C\x95"; break;   // ✕
            case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:   label = "\xE2\x97\x8B"; break;   // ○
            case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:   label = "\xE2\x96\xA1"; break;   // □
            case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: label = "\xE2\x96\xB3"; break;   // △
            default:                                label = "A"; break;
        }
    }
    SDL_snprintf(out, size, "%s", label);
}

static bool button(const RealGamepad* pads, SDL_GamepadButton which)
{
    return (pads->buttons & (1u << static_cast<uint32_t>(which))) != 0;
}

void real_gamepad_retropad(const RealGamepad* pads, RetroPad* pad)
{
    *pad = RetroPad{};
    if (pads->count == 0)
    {
        return;
    }
    struct ButtonMap
    {
        SDL_GamepadButton sdl;
        RetroPadButton    retro;
    };
    static const ButtonMap MAP[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, RetroPadButton::b},          {SDL_GAMEPAD_BUTTON_EAST, RetroPadButton::a},
        {SDL_GAMEPAD_BUTTON_WEST, RetroPadButton::y},           {SDL_GAMEPAD_BUTTON_NORTH, RetroPadButton::x},
        {SDL_GAMEPAD_BUTTON_BACK, RetroPadButton::select},      {SDL_GAMEPAD_BUTTON_START, RetroPadButton::start},
        {SDL_GAMEPAD_BUTTON_DPAD_UP, RetroPadButton::up},       {SDL_GAMEPAD_BUTTON_DPAD_DOWN, RetroPadButton::down},
        {SDL_GAMEPAD_BUTTON_DPAD_LEFT, RetroPadButton::left},   {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, RetroPadButton::right},
        {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, RetroPadButton::l},  {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, RetroPadButton::r},
        {SDL_GAMEPAD_BUTTON_LEFT_STICK, RetroPadButton::l3},    {SDL_GAMEPAD_BUTTON_RIGHT_STICK, RetroPadButton::r3},
    };
    for (size_t i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++)
    {
        if (button(pads, MAP[i].sdl))
        {
            retropad_press(pad, MAP[i].retro);
        }
    }
    if (pads->left_trigger > TRIGGER_THRESHOLD)
    {
        retropad_press(pad, RetroPadButton::l2);
    }
    if (pads->right_trigger > TRIGGER_THRESHOLD)
    {
        retropad_press(pad, RetroPadButton::r2);
    }
    pad->analog[0][0] = retropad_axis(pads->left_x);
    pad->analog[0][1] = retropad_axis(pads->left_y);
    pad->analog[1][0] = retropad_axis(pads->right_x);
    pad->analog[1][1] = retropad_axis(pads->right_y);
}

void real_gamepad_keyboard_retropad(RealGamepad* pads, bool typing, RetroPad* pad)
{
    *pad = RetroPad{};
    if (typing)
    {
        return;
    }
    // piccolo's default keyboard, built at the first call (frontends-common:
    // the keys bound to the RetroPad's buttons).
    if (!pads->keyboard_ready)
    {
        input_default_keyboard_bindings(&pads->keyboard);
        pads->keyboard_ready = true;
    }
    bool keys[INPUT_KEY_COUNT] = {};   // by the character each one types (frontends-common)
    input_sdl_keyboard_codes(keys, INPUT_KEY_COUNT);
    pad->buttons = input_keyboard_pad_buttons(&pads->keyboard, keys, INPUT_KEY_COUNT);
}
