// Button remapping (Game > Controls...): which keys and controller buttons are which of the
// game's buttons, for each player, and the port's own shortcuts. controls_menu.cpp has the
// window that changes them.
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <string>

namespace bindings {

// What can be bound. The game's buttons come first, in Button's bit order (bus.h), then co-op's
// bubble: both players have these. The port's own shortcuts belong to no player.
enum Action {
    Up, Down, Left, Right, B, C, A, Start, Bubble,
    kPlayerActions,
    Menu = kPlayerActions, FastForward, SaveState, LoadState, Screenshot, Rewind,
    kActions
};
constexpr int kPortActions = kActions - kPlayerActions;

// A controller input: 0 none, 1 + an SDL_GamepadButton, or one of the axes below (the triggers
// and the right stick, each held past a threshold). The left stick always moves as the D-pad
// does, and View (Back) is the menu's.
enum PadInput : int {
    kPadNone = 0,
    kPadAxes = 100,
    kPadLeftTrigger = kPadAxes, kPadRightTrigger, kPadRightLeft, kPadRightRight, kPadRightUp, kPadRightDown,
    kPadInputsEnd
};
constexpr int pad_button(SDL_GamepadButton b) { return 1 + (int)b; }

enum Device { Keyboard, Pad };

// Keyboard: SDL scancodes (0 none). The first keyboard layout is Player 1's, the second
// Player 2's; a controller reads as Player 2's bindings while Player 2 plays on it, and as
// Player 1's otherwise.
struct Bindings {
    Bindings();                                     // the defaults
    int player[2][2][kPlayerActions];               // [device][player][action]
    int port[2][kPortActions];                      // [device][action - kPlayerActions]

    // The input for `action` (`player_index` is 0 or 1; ignored for the port's own).
    int& at(Device device, int player_index, int action);
    int at(Device device, int player_index, int action) const { return const_cast<Bindings*>(this)->at(device, player_index, action); }
    bool operator==(const Bindings& o) const;
};

// The bindings in use (saved in settings.ini).
extern Bindings g_bindings;

// Keys and buttons that can't be bound: the menu's fixed ways in (F1, View, Android's Back),
// Escape (cancels), and the other fixed shortcuts.
bool reserved(Device device, int input);

// Binds `input` to the action. Where it was another action's, the two swap, or that action is
// left unbound when it can't have this one's old input. `note` says what happened to others
// (empty: nothing).
void assign(Bindings& b, Device device, int player_index, int action, int input, std::string& note);

const char* action_name(int action);
// How an input is called on screen. A controller's are named as on an Xbox controller, or as on
// `pad` (a PlayStation one's Cross and so on).
std::string key_label(int scancode);
std::string pad_label(int input, SDL_Gamepad* pad = nullptr);

// Reading them.
bool key_held(int scancode);
bool pad_held(SDL_Gamepad* pad, int input);
uint8_t keyboard_buttons(int player_index);         // Button bits (bus.h)
uint8_t pad_buttons(SDL_Gamepad* pad, int player_index);
// How far a stick must be pushed to count (the left stick as the D-pad, the right stick's
// directions as buttons), in percent of its travel (Game > Stick Deadzone); clamped to 10-90.
void set_stick_deadzone(int percent);
// The controller input an event newly presses (kPadNone: none). Every gamepad event must go
// through it: the axes are told by the value before.
int pad_pressed(const SDL_Event& event);

// settings.ini: one "key_p1_a = Z" line for each binding that isn't the default.
bool load_line(Bindings& b, const std::string& key, const std::string& value);  // false: not a binding
void save_lines(const Bindings& b, const std::function<void(const std::string& key, const std::string& value)>& line);

}  // namespace bindings
