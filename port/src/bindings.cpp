#include "bindings.h"

#include <cstdlib>
#include <cstring>
#include <map>
#include <utility>

#include "bus.h"

namespace bindings {

Bindings g_bindings;

namespace {

Sint16 g_stick_threshold = 13107;                   // 40% of full travel (set_stick_deadzone)
constexpr Sint16 kTriggerThreshold = 10000;

struct ActionInfo {
    const char* name;                               // on screen
    const char* key;                                // in settings.ini
};
const ActionInfo kInfo[kActions] = {
    {"Up", "up"}, {"Down", "down"}, {"Left", "left"}, {"Right", "right"},
    {"B", "b"}, {"C", "c"}, {"A", "a"}, {"Start", "start"}, {"Co-op Bubble", "bubble"},
    {"Open Menu", "menu"}, {"Fast Forward", "fast_forward"}, {"Save", "save_state"}, {"Load", "load_state"},
    {"Screenshot", "screenshot"}, {"Rewind", "rewind"},
};

struct Axis {
    SDL_GamepadAxis axis;
    int sign;
    const char* key;                                // in settings.ini
    const char* label;
};
const Axis kAxes[kPadInputsEnd - kPadAxes] = {
    {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1, "lefttrigger", "LT"},
    {SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1, "righttrigger", "RT"},
    {SDL_GAMEPAD_AXIS_RIGHTX, -1, "rightstick_left", "R-Stick Left"},
    {SDL_GAMEPAD_AXIS_RIGHTX, 1, "rightstick_right", "R-Stick Right"},
    {SDL_GAMEPAD_AXIS_RIGHTY, -1, "rightstick_up", "R-Stick Up"},
    {SDL_GAMEPAD_AXIS_RIGHTY, 1, "rightstick_down", "R-Stick Down"},
};

bool past(const Axis& a, int value)
{
    return value * a.sign > (a.axis >= SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? kTriggerThreshold : g_stick_threshold);
}

// The fast forward button works only in the story scenes and the bubble only in play, so the
// two may share an input (as they do by default on a controller, Y).
bool may_share(int a, int b)
{
    return (a == FastForward && b == Bubble) || (a == Bubble && b == FastForward);
}

// Whether the same input on both would clash. The players' controller bindings are for
// different controllers; a keyboard is shared.
bool clash(Device device, int p, int action, int other_p, int other)
{
    if (may_share(action, other))
        return false;
    const bool both_players = action < kPlayerActions && other < kPlayerActions;
    return device == Keyboard || !both_players || p == other_p;
}

template <typename F>
void each(F f)                                      // f(player, action), each binding once
{
    for (int p = 0; p < 2; p++)
        for (int a = 0; a < kPlayerActions; a++)
            f(p, a);
    for (int a = kPlayerActions; a < kActions; a++)
        f(0, a);
}

// The action's name, with whose it is.
std::string whose(int p, int action)
{
    return action < kPlayerActions ? "Player " + std::to_string(p + 1) + "'s " + kInfo[action].name : std::string(kInfo[action].name);
}

std::string ini_key(Device device, int p, int action)
{
    std::string s = device == Keyboard ? "key_" : "pad_";
    if (action < kPlayerActions)
        s += p ? "p2_" : "p1_";
    return s + kInfo[action].key;
}

std::string input_text(Device device, int input)
{
    if (!input)
        return "none";
    if (device == Keyboard) {
        const char* name = SDL_GetScancodeName((SDL_Scancode)input);
        // (The name must read back as the same key.)
        return name && *name && SDL_GetScancodeFromName(name) == input ? name : "#" + std::to_string(input);
    }
    if (input >= kPadAxes)
        return kAxes[input - kPadAxes].key;
    const char* name = SDL_GetGamepadStringForButton((SDL_GamepadButton)(input - 1));
    return name ? name : "none";
}

int input_from_text(Device device, const std::string& text)    // -1: not one
{
    if (text == "none")
        return 0;
    if (device == Keyboard) {
        if (text.size() > 1 && text[0] == '#') {
            const int n = std::atoi(text.c_str() + 1);
            return n > 0 && n < SDL_SCANCODE_COUNT ? n : -1;
        }
        const SDL_Scancode s = SDL_GetScancodeFromName(text.c_str());
        return s == SDL_SCANCODE_UNKNOWN ? -1 : (int)s;
    }
    for (int i = 0; i < kPadInputsEnd - kPadAxes; i++)
        if (text == kAxes[i].key)
            return kPadAxes + i;
    const SDL_GamepadButton button = SDL_GetGamepadButtonFromString(text.c_str());
    return button == SDL_GAMEPAD_BUTTON_INVALID ? -1 : pad_button(button);
}

}  // namespace

Bindings::Bindings()
{
    // In Action's order: up, down, left, right, B, C, A, Start, bubble.
    const int keys[2][kPlayerActions] = {
        {SDL_SCANCODE_UP, SDL_SCANCODE_DOWN, SDL_SCANCODE_LEFT, SDL_SCANCODE_RIGHT,
         SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_Z, SDL_SCANCODE_RETURN, SDL_SCANCODE_RSHIFT},
        {SDL_SCANCODE_W, SDL_SCANCODE_S, SDL_SCANCODE_A, SDL_SCANCODE_D,
         SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_F, SDL_SCANCODE_TAB, SDL_SCANCODE_LSHIFT}};
    const int pads[kPlayerActions] = {
        pad_button(SDL_GAMEPAD_BUTTON_DPAD_UP), pad_button(SDL_GAMEPAD_BUTTON_DPAD_DOWN),
        pad_button(SDL_GAMEPAD_BUTTON_DPAD_LEFT), pad_button(SDL_GAMEPAD_BUTTON_DPAD_RIGHT),
        pad_button(SDL_GAMEPAD_BUTTON_SOUTH),       // Xbox A
        pad_button(SDL_GAMEPAD_BUTTON_EAST),        // Xbox B
        pad_button(SDL_GAMEPAD_BUTTON_WEST),        // Xbox X
        pad_button(SDL_GAMEPAD_BUTTON_START),       // Xbox Menu
        pad_button(SDL_GAMEPAD_BUTTON_NORTH)};      // Xbox Y
    for (int p = 0; p < 2; p++) {
        std::memcpy(player[Keyboard][p], keys[p], sizeof(keys[p]));
        std::memcpy(player[Pad][p], pads, sizeof(pads));
    }
    const int port_keys[kPortActions] = {SDL_SCANCODE_UNKNOWN, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_F5, SDL_SCANCODE_F7,
                                         SDL_SCANCODE_F12, SDL_SCANCODE_R};
    const int port_pads[kPortActions] = {kPadNone, pad_button(SDL_GAMEPAD_BUTTON_NORTH), kPadNone, kPadNone,
                                         pad_button(SDL_GAMEPAD_BUTTON_MISC1),    // Share (Create, Capture)
                                         kPadLeftTrigger};
    std::memcpy(port[Keyboard], port_keys, sizeof(port_keys));
    std::memcpy(port[Pad], port_pads, sizeof(port_pads));
}

int& Bindings::at(Device device, int player_index, int action)
{
    return action < kPlayerActions ? player[device][player_index][action] : port[device][action - kPlayerActions];
}

bool Bindings::operator==(const Bindings& o) const
{
    return std::memcmp(player, o.player, sizeof(player)) == 0 && std::memcmp(port, o.port, sizeof(port)) == 0;
}

bool reserved(Device device, int input)
{
    if (device == Pad)
        return input == pad_button(SDL_GAMEPAD_BUTTON_BACK) || input == pad_button(SDL_GAMEPAD_BUTTON_GUIDE);
    switch (input) {
    case SDL_SCANCODE_F1:                           // the menu
    case SDL_SCANCODE_AC_BACK:
    case SDL_SCANCODE_ESCAPE:
    case SDL_SCANCODE_F2: case SDL_SCANCODE_F3: case SDL_SCANCODE_F4:   // Quick Settings
    case SDL_SCANCODE_F9:                           // snapshots (Debug builds)
    case SDL_SCANCODE_F11:                          // fullscreen
    case SDL_SCANCODE_LALT: case SDL_SCANCODE_RALT: // the game gets no keys while one is held
    case SDL_SCANCODE_LGUI: case SDL_SCANCODE_RGUI:
        return true;
    default:
        return false;
    }
}

void assign(Bindings& b, Device device, int p, int action, int input, std::string& note)
{
    note.clear();
    const int old = b.at(device, p, action);
    if (input == old)
        return;
    b.at(device, p, action) = input;
    if (!input)
        return;
    each([&](int q, int other) {
        if ((q == p && other == action) || b.at(device, q, other) != input || !clash(device, p, action, q, other))
            return;
        // The other action gets the old input, unless that is none or would clash in turn (an
        // input fast forward shares with the bubble, or the other player's).
        bool free = old != 0;
        each([&](int r, int third) {
            if (!(r == q && third == other) && b.at(device, r, third) == old && clash(device, q, other, r, third))
                free = false;
        });
        b.at(device, q, other) = free ? old : 0;
#ifdef __ANDROID__
        if (q == 1 && other < kPlayerActions)       // (Player 2's aren't shown: no co-op on Android yet)
            return;
#endif
        if (!note.empty())
            note += "\n";
        note += whose(q, other) + (free ? " is now " + (device == Keyboard ? key_label(old) : pad_label(old)) + "."
                                        : " now has nothing set.");
    });
}

const char* action_name(int action)
{
    return kInfo[action].name;
}

std::string key_label(int scancode)
{
    if (scancode == SDL_SCANCODE_UNKNOWN)
        return "(none)";
    if (scancode == SDL_SCANCODE_RETURN)
        return "Enter";
    const char* name = SDL_GetScancodeName((SDL_Scancode)scancode);
    return name && *name ? name : "Key " + std::to_string(scancode);
}

std::string pad_label(int input, SDL_Gamepad* pad)
{
    if (input == kPadNone)
        return "(none)";
    if (input >= kPadAxes && input < kPadInputsEnd)
        return kAxes[input - kPadAxes].label;
    const auto button = (SDL_GamepadButton)(input - 1);
    switch (pad ? SDL_GetGamepadButtonLabel(pad, button) : SDL_GAMEPAD_BUTTON_LABEL_UNKNOWN) {
    case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
    case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
    case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
    case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
    case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
    case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
    case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
    case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
    default: break;
    }
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "A";
    case SDL_GAMEPAD_BUTTON_EAST: return "B";
    case SDL_GAMEPAD_BUTTON_WEST: return "X";
    case SDL_GAMEPAD_BUTTON_NORTH: return "Y";
    case SDL_GAMEPAD_BUTTON_BACK: return "View";
    case SDL_GAMEPAD_BUTTON_GUIDE: return "Guide";
    case SDL_GAMEPAD_BUTTON_START: return "Menu";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "L-Stick Press";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "R-Stick Press";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "LB";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "RB";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "D-pad Up";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "D-pad Down";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "D-pad Left";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "D-pad Right";
    case SDL_GAMEPAD_BUTTON_MISC1: return "Share";
    default: break;
    }
    const char* name = SDL_GetGamepadStringForButton(button);
    return name ? name : "Button " + std::to_string(input - 1);
}

bool key_held(int scancode)
{
    return scancode > 0 && scancode < SDL_SCANCODE_COUNT && SDL_GetKeyboardState(nullptr)[scancode];
}

bool pad_held(SDL_Gamepad* pad, int input)
{
    if (input >= kPadAxes && input < kPadInputsEnd) {
        const Axis& a = kAxes[input - kPadAxes];
        return past(a, SDL_GetGamepadAxis(pad, a.axis));
    }
    if (input == kPadNone)
        return false;
    // View held with LB or RB saves or loads a state: the game doesn't get them then.
    const auto button = (SDL_GamepadButton)(input - 1);
    if ((button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)
        && SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK))
        return false;
    return SDL_GetGamepadButton(pad, button);
}

uint8_t keyboard_buttons(int player_index)
{
    uint8_t b = 0;
    for (int i = 0; i < 8; i++)
        if (key_held(g_bindings.player[Keyboard][player_index][i]))
            b |= (uint8_t)(1 << i);
    return b;
}

void set_stick_deadzone(int percent)
{
    percent = percent < 10 ? 10 : percent > 90 ? 90 : percent;
    g_stick_threshold = (Sint16)(32767 * percent / 100);
}

uint8_t pad_buttons(SDL_Gamepad* pad, int player_index)
{
    uint8_t b = 0;
    for (int i = 0; i < 8; i++)
        if (pad_held(pad, g_bindings.player[Pad][player_index][i]))
            b |= (uint8_t)(1 << i);
    const Sint16 x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX);
    const Sint16 y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
    if (y < -g_stick_threshold) b |= BTN_UP;
    if (y > g_stick_threshold) b |= BTN_DOWN;
    if (x < -g_stick_threshold) b |= BTN_LEFT;
    if (x > g_stick_threshold) b |= BTN_RIGHT;
    return b;
}

int pad_pressed(const SDL_Event& event)
{
    static std::map<std::pair<SDL_JoystickID, int>, int> last;  // each axis's last value
    if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
        return pad_button((SDL_GamepadButton)event.gbutton.button);
    if (event.type != SDL_EVENT_GAMEPAD_AXIS_MOTION)
        return kPadNone;
    int& before = last[{event.gaxis.which, (int)event.gaxis.axis}];
    const int was = before;
    before = event.gaxis.value;
    for (int i = 0; i < kPadInputsEnd - kPadAxes; i++)
        if (kAxes[i].axis == event.gaxis.axis && past(kAxes[i], event.gaxis.value) && !past(kAxes[i], was))
            return kPadAxes + i;
    return kPadNone;
}

bool load_line(Bindings& b, const std::string& key, const std::string& value)
{
    for (Device device : {Keyboard, Pad}) {
        bool found = false;
        each([&](int p, int action) {
            if (found || key != ini_key(device, p, action))
                return;
            found = true;
            const int input = input_from_text(device, value);
            if (input >= 0 && !reserved(device, input))     // (else the default stays)
                b.at(device, p, action) = input;
        });
        if (found)
            return true;
    }
    return false;
}

void save_lines(const Bindings& b, const std::function<void(const std::string&, const std::string&)>& line)
{
    const Bindings defaults;
    for (Device device : {Keyboard, Pad})
        each([&](int p, int action) {
            const int input = b.at(device, p, action);
            if (input != defaults.at(device, p, action))
                line(ini_key(device, p, action), input_text(device, input));
        });
}

}  // namespace bindings
