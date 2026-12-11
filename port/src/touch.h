// On-screen touch controls (Android): a D-pad, A, B and C, Start and a menu button, drawn over
// the game. See touch.cpp.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

// The window the controls are drawn over (its safe area keeps them off a camera cutout).
void touch_init(SDL_Window* window);

// The controls are showing (no controller in use).
bool touch_shown();

// Passes an event to the touch controls: fingers press them, and a controller hides them
// until the screen is touched again.
void touch_event(const SDL_Event& event);

// The game buttons the fingers hold (BTN_* in bus.h).
uint8_t touch_buttons();

// True once after the menu button is tapped.
bool touch_menu_tapped();

// Where the controls in the top right corner (the menu button, and Rewind under it) begin, from
// the left: things shown at the top right keep left of it. The screen's width while hidden.
float touch_top_right_left();

// Lets go of every finger (the menu opened over them).
void touch_release();

// Shows the fast forward button (>>, under A, B and C) or hides it: shown only during the
// game's story scenes. It is not a game button.
void touch_show_fast_forward(bool shown);

// A finger holds the fast forward button (while it is shown).
bool touch_fast_forward();

// Shows the Rewind button (<<) or hides
// it: shown while Rewind is on and allowed (rewind.h), in the corner TouchLook chooses; bottom
// right, not during the story scenes (fast forward's place then). It is not a game button.
void touch_show_rewind(bool shown);

// A finger holds the Rewind button (while it is shown).
bool touch_rewind();

// How the controls look (Game > Controls... > Touch): size and opacity in percent, and how far
// the D-pad and the buttons are moved in from the sides and up from the bottom, in hundredths of
// the screen's height. All as at first: {}.
struct TouchLook {
    int size = 100, opacity = 100, in = 0, up = 0;
    int rewind_corner = 0;          // the Rewind button's: 0 bottom right, 1 bottom left, 2 top left, 3 top right
};
void touch_set_look(const TouchLook& look);

// Shows the controls on a desktop too (testing: --show-touch).
void touch_force_shown();

// Draws the controls, if they are showing, into the current ImGui frame (behind the menu).
void touch_draw();
