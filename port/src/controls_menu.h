// The menu's Game > Controls... window (button remapping, and the touch controls' size, opacity
// and place) and Game > Volume. menu.cpp draws them with the rest of the menu.
#pragma once

#include <SDL3/SDL.h>

struct Settings;

// The settings they edit in place (the bindings are bindings.h's g_bindings); call once.
void controls_menu_init(Settings* settings);

// The items in the Game menu. True when a setting changed and should be saved.
bool controls_menu_items();

// The Controls window, while it is open. True when a setting changed and should be saved.
bool controls_window();
bool controls_window_open();
bool controls_window_focused();
void controls_window_close();

// Waiting for a key or button to bind. Events go to controls_capture_event first, which returns
// true for the ones it took (nothing else should see them).
bool controls_capturing();
bool controls_capture_event(const SDL_Event& event);
void controls_capture_cancel();
// The controller input (bindings.h) the last event given to controls_capture_event newly pressed.
int controls_pad_pressed();

// Before ImGui's new frame: keeps controllers from moving in the menu while a button is being
// bound, until it is let go.
void controls_menu_new_frame();

// The touch controls show over the menu (the window's Touch tab is open).
bool controls_touch_preview();
