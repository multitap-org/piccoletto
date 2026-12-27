#pragma once

// The game's own touch on REMOTE PLAY (the DS's lower screen, a core's mouse
// or lightgun): a finger that goes down on the picture, not on the pad's
// parts nor on the squares or the HUD card over it, is the game's until it
// comes up. The desktop's and the browser's mouse too: its left button is a
// finger, and once clicked there it also points and has its other buttons
// (every device joins with a press: Andrés, 2026-12-27). Sent to the host by
// hosts_send_pointer.

struct NetPointerState;
struct PadFrame;
struct PadLayout;
struct StatsHudRect;
struct StreamView;
struct TouchUi;

struct GamePointer
{
    bool mouse_joined = false;   // the mouse was clicked on the picture (this connection)
};

// Takes the fingers that just went down on the picture, once the pad was
// played and the HUD card dragged. `layout` nullptr: no pad over it;
// `squares` nullptr: none (retro pixels).
void game_pointer_claim(const TouchUi* ui, const StreamView* view, const PadFrame* frame, const PadLayout* layout,
                        const StatsHudRect* squares);

// Where it is this frame, once the screen is drawn. Nothing while something
// covers the picture (ui->fingers nullptr).
void game_pointer_update(GamePointer* pointer, const TouchUi* ui, const StreamView* view, NetPointerState* state);
