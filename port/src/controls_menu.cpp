#include "controls_menu.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "bindings.h"
#include "rumble.h"
#include "settings.h"
#include "touch.h"

#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_sdl3.h"

namespace {

using bindings::g_bindings;

constexpr const char* kWindow = "Controls";
constexpr Uint64 kCaptureMs = 10000;                // no press for this long: cancelled

Settings* g_settings = nullptr;
bool g_window = false, g_focus_window = false;
bool g_touch_tab = false;                           // the Touch tab was drawn this frame

struct Capture {
    bool active = false;
    bindings::Device device = bindings::Keyboard;
    int player = 0, action = 0;
    Uint64 until = 0;
} g_capture;
bool g_captured = false;                            // a binding changed since the last frame: save
bool g_pads_off = false;                            // controllers kept out of ImGui
int g_pressed = 0;                                  // controls_pad_pressed
bool g_view_cancelled = false;                      // View cancelled: letting go of it does nothing more
std::string g_note;                                 // what the last change did, under the table

bool any_pad_input_held()
{
    int count = 0;
    bool held = false;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count && !held; i++)
            if (SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i])) {
                for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++)
                    held |= SDL_GetGamepadButton(pad, (SDL_GamepadButton)b);
                for (int a = bindings::kPadAxes; a < bindings::kPadInputsEnd; a++)
                    held |= bindings::pad_held(pad, a);
            }
        SDL_free(ids);
    }
    return held;
}

SDL_Gamepad* first_pad()
{
    int count = 0;
    SDL_Gamepad* pad = nullptr;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        if (count > 0)
            pad = SDL_GetGamepadFromID(ids[0]);
        SDL_free(ids);
    }
    return pad;
}

std::string label(bindings::Device device, int input)
{
    return device == bindings::Keyboard ? bindings::key_label(input) : bindings::pad_label(input, first_pad());
}

void start_capture(bindings::Device device, int player, int action)
{
    g_capture = {true, device, player, action, SDL_GetTicks() + kCaptureMs};
    g_note.clear();
}

void bind(int input)
{
    if (bindings::reserved(g_capture.device, input)) {
        g_note = label(g_capture.device, input) + " can't be used here: its use is fixed.";
        return;
    }
    bindings::assign(g_bindings, g_capture.device, g_capture.player, g_capture.action, input, g_note);
    g_capture.active = false;
    g_captured = true;
}

// One action's keyboard and controller cells.
void cell(bindings::Device device, int player, int action)
{
    ImGui::TableNextColumn();
    const bool capturing = g_capture.active && g_capture.device == device && g_capture.action == action
                           && (action >= bindings::kPlayerActions || g_capture.player == player);
    const int input = g_bindings.at(device, player, action);
    char text[96];
    std::snprintf(text, sizeof(text), "%s###%d.%d.%d",
                  capturing ? (device == bindings::Keyboard ? "Press a key..." : "Press a button...") : label(device, input).c_str(),
                  (int)device, player, action);
    if (capturing)
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    if (ImGui::Button(text, ImVec2(-FLT_MIN, 0))) {
        if (capturing)
            controls_capture_cancel();              // (clicked again)
        else
            start_capture(device, player, action);
    }
    if (capturing)
        ImGui::PopStyleColor();
    // Delete, or Y on a controller, leaves it with nothing set.
    else if (!g_capture.active && ImGui::IsItemFocused() && input
             && (ImGui::IsKeyPressed(ImGuiKey_Delete, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false))) {
        bindings::assign(g_bindings, device, player, action, 0, g_note);
        g_captured = true;
    }
}

void table(int player, int first, int last)
{
    const float em = ImGui::GetFontSize();
    if (!ImGui::BeginTable("bindings", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit))
        return;
    ImGui::TableSetupColumn("Button", ImGuiTableColumnFlags_WidthFixed, em * 8);
    ImGui::TableSetupColumn("Keyboard", ImGuiTableColumnFlags_WidthFixed, em * 10);
    ImGui::TableSetupColumn("Controller", ImGuiTableColumnFlags_WidthFixed, em * 10);
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    for (const char* heading : {"Button", "Keyboard", "Controller"}) {  // (plain text: nothing to move onto)
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(heading);
    }
    // The game's buttons in the order a player thinks of them.
    static constexpr int kOrder[bindings::kActions] = {
        bindings::Up, bindings::Down, bindings::Left, bindings::Right, bindings::A, bindings::B, bindings::C, bindings::Start,
        bindings::Bubble, bindings::Menu, bindings::FastForward, bindings::SaveState, bindings::LoadState,
        bindings::Screenshot, bindings::Rewind};
    for (int i = first; i < last; i++) {
        const int action = kOrder[i];
#ifdef __ANDROID__
        if (action == bindings::Bubble)             // (no co-op on Android yet)
            continue;
#endif
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(bindings::action_name(action));
        cell(bindings::Keyboard, player, action);
        cell(bindings::Pad, player, action);
    }
    ImGui::EndTable();
}

// Sliders for the touch controls; true when one is finished.
bool touch_settings()
{
    Settings& s = *g_settings;
    bool save = false;
    auto slider = [&](const char* name, int* value, int low, int high, const char* format) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
        ImGui::SliderInt(name, value, low, high, format, ImGuiSliderFlags_AlwaysClamp);
        save |= ImGui::IsItemDeactivatedAfterEdit();
    };
    slider("Size", &s.touch_size, 60, 130, "%d%%");
    slider("Opacity", &s.touch_opacity, 20, 200, "%d%%");
    slider("In from the Sides", &s.touch_in, 0, 30, "%d");
    slider("Up from the Bottom", &s.touch_up, 0, 40, "%d");
    static constexpr const char* kCorners[4] = {"Bottom Right", "Bottom Left", "Top Left", "Top Right"};
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 14);
    int corner = std::clamp(s.touch_rewind_corner, 0, 3);
    if (ImGui::Combo("Rewind Button", &corner, kCorners, 4) && corner != s.touch_rewind_corner) {
        s.touch_rewind_corner = corner;
        save = true;
    }
    ImGui::SetItemTooltip("The corner the Rewind button (<<) sits in, while Rewind is on\n"
                          "(Enhancements > Gameplay). Bottom right, it gives way to fast forward\n"
                          "in the story scenes.");
    ImGui::Spacing();
    if (ImGui::Button("Reset Touch Controls")) {
        const Settings defaults;
        s.touch_size = defaults.touch_size;
        s.touch_opacity = defaults.touch_opacity;
        s.touch_in = defaults.touch_in;
        s.touch_up = defaults.touch_up;
        s.touch_rewind_corner = defaults.touch_rewind_corner;
        save = true;
    }
    return save;
}

}  // namespace

void controls_menu_init(Settings* settings)
{
    g_settings = settings;
}

bool controls_menu_items()
{
    bool save = false;
    if (ImGui::MenuItem("Controls...")) {
        g_window = g_focus_window = true;
        g_note.clear();
    }
    ImGui::SetItemTooltip("Choose the keys and controller buttons.");
    if (ImGui::BeginMenu("Volume")) {
        auto slider = [&](const char* name, int* value) {
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
            ImGui::SliderInt(name, value, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp);
            save |= ImGui::IsItemDeactivatedAfterEdit();
        };
        slider("Master", &g_settings->master_volume);
        slider("Music (MD+ too)", &g_settings->music_volume);
        slider("Sound Effects", &g_settings->effects_volume);
        ImGui::EndMenu();
    }
    const bool can_rumble = rumble::available();
    if (!can_rumble)
        ImGui::BeginDisabled();
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::SliderInt("Rumble Intensity", &g_settings->rumble, 0, 100,
                     g_settings->rumble <= 0 ? "Off" : "%d%%", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        save = true;
        rumble::test_pulse(g_settings->rumble);
    }
    if (!can_rumble)
        ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(can_rumble ? "How strongly the controller rumbles; 0 is off."
                                     : "No controller that can rumble is connected.");
    ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8);
    ImGui::SliderInt("Stick Deadzone", &g_settings->stick_deadzone, 10, 90, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    save |= ImGui::IsItemDeactivatedAfterEdit();
    ImGui::SetItemTooltip("How far a stick must be pushed before it counts as a direction: lower\nreacts to a lighter push, higher ignores a worn stick's drift. 40%% at first.");
    return save;
}

bool controls_window_open() { return g_window; }

bool controls_window_focused()
{
    const ImGuiWindow* w = ImGui::GetCurrentContext()->NavWindow;
    return g_window && w && w->RootWindow && std::string(w->RootWindow->Name) == kWindow;
}

void controls_window_close()
{
    g_window = false;
    controls_capture_cancel();
}

bool controls_window()
{
    g_touch_tab = false;
    if (!g_window)
        return false;
    bool save = g_captured;
    g_captured = false;
    if (g_capture.active && SDL_GetTicks() >= g_capture.until)
        controls_capture_cancel();
    if (g_focus_window) {
        ImGui::SetNextWindowFocus();
        g_focus_window = false;
    }
    const ImGuiViewport* view = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x * 0.5f, view->WorkPos.y + view->WorkSize.y * 0.5f),
                            ImGuiCond_FirstUseEver, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), view->WorkSize);   // (scrolls on a small screen)
    if (ImGui::Begin(kWindow, &g_window, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
        if (ImGui::BeginTabBar("tabs")) {
            bool buttons = false;                   // a tab with bindings is open
            auto tab = [&](const char* name, int player, int first, int last) {
                if (!ImGui::BeginTabItem(name))
                    return false;
                buttons = true;
                table(player, first, last);
                ImGui::EndTabItem();
                return true;
            };
#ifdef __ANDROID__
            tab("Buttons", 0, 0, bindings::kPlayerActions);     // (no co-op on Android yet)
#else
            tab("Player 1", 0, 0, bindings::kPlayerActions);
            if (tab("Player 2", 1, 0, bindings::kPlayerActions))
                ImGui::TextDisabled("Two-player co-op.");
#endif
            if (tab("Shortcuts", 0, bindings::kPlayerActions, bindings::kActions)) {
                ImGui::TextDisabled("F1 and the View button always open the menu; View + LB saves\n"
                                    "and View + RB loads. Fast Forward works in story scenes.");
            }
            if (touch_shown() && ImGui::BeginTabItem("Touch")) {
                g_touch_tab = true;
                save |= touch_settings();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            if (g_capture.active) {
                if (!buttons)
                    controls_capture_cancel();      // (another tab was clicked)
                else
                    ImGui::Text("Escape or the View button cancels (%d).",
                                (int)((g_capture.until - std::min(g_capture.until, SDL_GetTicks())) / 1000) + 1);
            } else if (buttons) {
                ImGui::TextDisabled("Choose one to change it; Delete or Y clears it.");
            }
            if (buttons && !g_note.empty())
                ImGui::TextUnformatted(g_note.c_str());
            if (buttons) {
                ImGui::Spacing();
                if (ImGui::Button("Reset All to Defaults")) {
                    g_bindings = bindings::Bindings();
                    g_note = "Every key and button is as it was at first.";
                    g_capture.active = false;
                    save = true;
                }
            }
        }
    }
    ImGui::End();
    if (!g_window)
        controls_capture_cancel();
    return save;
}

bool controls_capturing() { return g_capture.active; }

void controls_capture_cancel() { g_capture.active = false; }

bool controls_capture_event(const SDL_Event& event)
{
    // (The axes are told by their last value, so every event is looked at.)
    const int pressed = g_pressed = bindings::pad_pressed(event);
    if (event.type == SDL_EVENT_GAMEPAD_BUTTON_UP && event.gbutton.button == SDL_GAMEPAD_BUTTON_BACK && g_view_cancelled) {
        g_view_cancelled = false;
        return true;
    }
    if (!g_capture.active)
        return false;
    switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
        if (event.key.repeat)
            return true;                            // the key that started it, still held
        if (event.key.scancode == SDL_SCANCODE_ESCAPE || event.key.scancode == SDL_SCANCODE_AC_BACK)
            controls_capture_cancel();
        else if (g_capture.device == bindings::Keyboard)
            bind((int)event.key.scancode);
        return true;
    case SDL_EVENT_TEXT_INPUT:
        return true;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (event.gbutton.button == SDL_GAMEPAD_BUTTON_BACK) {
            controls_capture_cancel();
            g_view_cancelled = true;
            return true;
        }
        [[fallthrough]];
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (pressed && g_capture.device == bindings::Pad)
            bind(pressed);
        return true;
    default:
        return false;
    }
}

int controls_pad_pressed() { return g_pressed; }

void controls_menu_new_frame()
{
    if (g_capture.active && !g_window)
        controls_capture_cancel();
    const bool off = g_capture.active || (g_pads_off && any_pad_input_held());
    if (off == g_pads_off)
        return;
    g_pads_off = off;
    if (off)
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_Manual, nullptr, 0);
    else
        ImGui_ImplSDL3_SetGamepadMode(ImGui_ImplSDL3_GamepadMode_AutoAll);
    ImGui::GetIO().ClearInputKeys();
}

bool controls_touch_preview() { return g_touch_tab; }
