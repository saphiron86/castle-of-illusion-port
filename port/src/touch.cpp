// On-screen touch controls.
//
// Sized from the screen's height so they sit under the thumbs on any phone: the D-pad at the
// bottom left, A, B and C rising to the right like the Genesis pad's row, Start at the bottom
// in the middle and the menu button in the top right corner. During the game's story scenes
// a fast forward button (>>) shows under A, B and C, shaped like Start; Rewind's (<<), the same
// shape, sits under the menu button, out of the thumbs' way in play. A finger that lands on the D-pad
// steers it wherever it slides; any other finger presses whichever button it is over, so a
// thumb can roll from one button to the next. They show on Android while no controller is in
// use: a controller's buttons hide them, a touch brings them back.

#include "touch.h"

#include "bus.h"

#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct Finger {
    SDL_FingerID id;
    float x, y;                                     // in ImGui's display units
    bool dpad;                                      // landed on the D-pad: steers it
};

SDL_Window* g_window = nullptr;
std::vector<Finger> g_fingers;
bool g_menu_tapped = false;
TouchLook g_look;
bool g_fast_forward_shown = false;
bool g_rewind_shown = false;
#ifdef __ANDROID__
bool g_shown = true;
#else
bool g_shown = false;                               // desktops have a keyboard
#endif

struct Layout {
    float u;                                        // a hundredth of the screen's height
    float scale;                                    // the size chosen (1: 100%)
    ImVec2 dpad; float dpad_radius;
    ImVec2 face[3]; float face_radius;              // A, B, C
    ImVec2 start, start_half;                       // centre and half size
    ImVec2 forward, forward_half;                   // fast forward: centre and half size
    ImVec2 menu; float menu_radius;
    ImVec2 rewind, rewind_half;                     // Rewind: centre and half size
};

Layout layout()
{
    const ImVec2 size = ImGui::GetIO().DisplaySize;
    Layout l;
    const float u = l.u = size.y / 100.0f, w = size.x, h = size.y;
    // The D-pad and A, B and C grow from their corners of the screen (moved in and up from them
    // by the settings); their margins stay.
    const float s = l.scale = g_look.size / 100.0f;
    const float in = g_look.in * u, up = g_look.up * u;
    l.dpad_radius = 18 * s * u;
    l.dpad = ImVec2(in + (6 + 18 * s) * u, h - up - (9 + 18 * s) * u);
    l.face_radius = 8.5f * s * u;
    l.face[0] = ImVec2(w - in - (3.5f + 48.5f * s) * u, h - up - (8.5f + 8.5f * s) * u);
    l.face[1] = ImVec2(w - in - (3.5f + 28.5f * s) * u, h - up - (8.5f + 16.5f * s) * u);
    l.face[2] = ImVec2(w - in - (3.5f + 8.5f * s) * u, h - up - (8.5f + 24.5f * s) * u);
    l.start = ImVec2(w / 2, h - 6 * u);
    l.start_half = ImVec2(8 * u, 3 * u);
    // Fast forward: Start's size, under the row of A, B and C (below B and C, right of A),
    // its touch area (as large as Start's) clear of theirs.
    l.forward = ImVec2(w - in - (3.5f + 18.5f * s) * u, h - up - 7 * u);
    l.forward_half = l.start_half;
    // The menu button keeps inside the safe area: phones draw into the camera's cutout, which
    // sits in a corner in landscape. There is room beside a 16:9 picture on wider screens.
    float right = w, top = 0;
    SDL_Rect safe;
    if (g_window && SDL_GetWindowSafeArea(g_window, &safe) && safe.w > 0) {
        right = (float)(safe.x + safe.w);
        top = (float)safe.y;
    }
    l.menu = ImVec2(right - 7 * u, top + 7 * u);
    l.menu_radius = 4.5f * u;
    // Rewind: Start's size, in the corner chosen (TouchLook::rewind_corner). At the bottom it
    // moves in and up with the buttons; at the top it keeps inside the safe area, as the menu
    // button does.
    l.rewind_half = l.start_half;
    const float half = l.rewind_half.x;
    switch (g_look.rewind_corner) {
    case 1:                                         // bottom left, under the D-pad's corner
        l.rewind = ImVec2(in + 2.5f * u + half, h - up - 5 * u);
        break;
    case 2: {                                       // top left, level with the menu button
        float left = 0;
        if (g_window && SDL_GetWindowSafeArea(g_window, &safe) && safe.w > 0)
            left = (float)safe.x;
        l.rewind = ImVec2(left + 2.5f * u + half, top + 7 * u);
        break;
    }
    case 3:                                         // top right, under the menu button (touch areas apart)
        l.rewind = ImVec2(l.menu.x + l.menu_radius - half, top + 23 * u);
        break;
    default:                                        // bottom right, under C (fast forward's place in story scenes)
        l.rewind = ImVec2(w - in - 2.5f * u - half, h - up - 7 * u);
        break;
    }
    return l;
}

float distance(ImVec2 a, float x, float y)
{
    return std::hypot(x - a.x, y - a.y);
}

constexpr uint8_t kFaceButtons[3] = {BTN_A, BTN_B, BTN_C};

uint8_t dpad_buttons(const Layout& l, float x, float y)
{
    const float dx = x - l.dpad.x, dy = y - l.dpad.y;
    if (std::hypot(dx, dy) < 0.2f * l.dpad_radius)
        return 0;
    // Eight sectors of 45 degrees: the diagonals press two directions.
    const int sector = (int)std::lround(std::atan2(dy, dx) / (3.14159265f / 4)) & 7;
    static constexpr uint8_t kSectors[8] = {
        BTN_RIGHT, BTN_RIGHT | BTN_DOWN, BTN_DOWN, BTN_DOWN | BTN_LEFT,
        BTN_LEFT, BTN_LEFT | BTN_UP, BTN_UP, BTN_UP | BTN_RIGHT};
    return kSectors[sector];
}

uint8_t finger_buttons(const Layout& l, const Finger& f)
{
    if (f.dpad)
        return dpad_buttons(l, f.x, f.y);
    uint8_t b = 0;
    for (int i = 0; i < 3; i++)
        if (distance(l.face[i], f.x, f.y) < 1.2f * l.face_radius)
            b |= kFaceButtons[i];
    if (std::fabs(f.x - l.start.x) < l.start_half.x + 2 * l.u && std::fabs(f.y - l.start.y) < l.start_half.y + 3 * l.u)
        b |= BTN_START;
    return b;
}

bool finger_on_forward(const Layout& l, const Finger& f)
{
    return !f.dpad && std::fabs(f.x - l.forward.x) < l.forward_half.x + 2 * l.u
           && std::fabs(f.y - l.forward.y) < l.forward_half.y + 3 * l.u;
}

bool finger_on_rewind(const Layout& l, const Finger& f)
{
    return !f.dpad && std::fabs(f.x - l.rewind.x) < l.rewind_half.x + 2 * l.u
           && std::fabs(f.y - l.rewind.y) < l.rewind_half.y + 3 * l.u;
}

}  // namespace

void touch_init(SDL_Window* window)
{
    g_window = window;
    if (SDL_IsTV())                                 // no touch screen: a remote or a controller
        g_shown = false;
}

bool touch_shown()
{
    return g_shown;
}

void touch_event(const SDL_Event& event)
{
    switch (event.type) {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION: {
        const ImVec2 size = ImGui::GetIO().DisplaySize;
        const float x = event.tfinger.x * size.x, y = event.tfinger.y * size.y;
        for (Finger& f : g_fingers)
            if (f.id == event.tfinger.fingerID) {
                f.x = x;
                f.y = y;
                return;
            }
        if (event.type != SDL_EVENT_FINGER_DOWN)
            return;
#ifdef __ANDROID__
        g_shown = true;
#endif
        if (!g_shown)
            return;
        const Layout l = layout();
        if (distance(l.menu, x, y) < 2 * l.menu_radius) {
            g_menu_tapped = true;
            return;
        }
        g_fingers.push_back({event.tfinger.fingerID, x, y, distance(l.dpad, x, y) < 1.3f * l.dpad_radius});
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        for (size_t i = 0; i < g_fingers.size(); i++)
            if (g_fingers[i].id == event.tfinger.fingerID) {
                g_fingers.erase(g_fingers.begin() + i);
                break;
            }
        break;
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        g_shown = false;
        g_fingers.clear();
        break;
    default:
        break;
    }
}

void touch_set_look(const TouchLook& look)
{
    g_look = look;
}

uint8_t touch_buttons()
{
    if (!g_shown)
        return 0;
    const Layout l = layout();
    uint8_t b = 0;
    for (const Finger& f : g_fingers)
        b |= finger_buttons(l, f);
    return b;
}

float touch_top_right_left()
{
    if (!touch_shown())
        return ImGui::GetIO().DisplaySize.x;
    const Layout l = layout();
    float left = l.menu.x - l.menu_radius - 2 * l.u;
    if (g_rewind_shown && l.rewind.y - l.rewind_half.y < l.menu.y + 2 * l.menu_radius)
        left = std::min(left, l.rewind.x - l.rewind_half.x - 2 * l.u);
    return left;
}

bool touch_menu_tapped()
{
    const bool tapped = g_menu_tapped;
    g_menu_tapped = false;
    return tapped;
}

void touch_release()
{
    g_fingers.clear();
}

void touch_show_fast_forward(bool shown)
{
    g_fast_forward_shown = shown;
}

bool touch_fast_forward()
{
    if (!g_shown || !g_fast_forward_shown)
        return false;
    const Layout l = layout();
    for (const Finger& f : g_fingers)
        if (finger_on_forward(l, f))
            return true;
    return false;
}

void touch_show_rewind(bool shown)
{
    g_rewind_shown = shown;
}

// Bottom right, the Rewind button gives way to fast forward in the story scenes.
bool rewind_visible()
{
    return g_rewind_shown && !(g_look.rewind_corner == 0 && g_fast_forward_shown);
}

bool touch_rewind()
{
    if (!g_shown || !rewind_visible())
        return false;
    const Layout l = layout();
    for (const Finger& f : g_fingers)
        if (finger_on_rewind(l, f))
            return true;
    return false;
}

void touch_force_shown()
{
    g_shown = true;
}

void touch_draw()
{
    if (!g_shown)
        return;
    const Layout l = layout();
    const uint8_t held = touch_buttons();
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    auto white = [](int alpha) { return IM_COL32(255, 255, 255, std::min(255, alpha * g_look.opacity / 100)); };
    const ImU32 fill = white(40), pressed = white(110), line = white(120), text = white(170);
    const float thick = 0.4f * l.u;

    // D-pad: a ring, with the held direction's arrows lit.
    draw->AddCircleFilled(l.dpad, l.dpad_radius, fill, 48);
    draw->AddCircle(l.dpad, l.dpad_radius, line, 48, thick);
    struct Arrow { uint8_t button; float dx, dy; };
    for (const Arrow& a : {Arrow{BTN_UP, 0, -1}, Arrow{BTN_DOWN, 0, 1}, Arrow{BTN_LEFT, -1, 0}, Arrow{BTN_RIGHT, 1, 0}}) {
        const ImVec2 tip(l.dpad.x + a.dx * 0.8f * l.dpad_radius, l.dpad.y + a.dy * 0.8f * l.dpad_radius);
        const ImVec2 base(l.dpad.x + a.dx * 0.5f * l.dpad_radius, l.dpad.y + a.dy * 0.5f * l.dpad_radius);
        const float s = 0.22f * l.dpad_radius;
        draw->AddTriangleFilled(tip, ImVec2(base.x - a.dy * s, base.y + a.dx * s), ImVec2(base.x + a.dy * s, base.y - a.dx * s),
                                held & a.button ? pressed : line);
    }

    ImFont* font = ImGui::GetFont();
    const float letter = 7 * l.u * l.scale;
    auto label = [&](ImVec2 centre, const char* s, float size) {
        const ImVec2 extent = font->CalcTextSizeA(size, 1e9f, 0, s);
        draw->AddText(font, size, ImVec2(centre.x - extent.x / 2, centre.y - extent.y / 2), text, s);
    };
    static constexpr const char* kNames[3] = {"A", "B", "C"};
    for (int i = 0; i < 3; i++) {
        draw->AddCircleFilled(l.face[i], l.face_radius, held & kFaceButtons[i] ? pressed : fill, 40);
        draw->AddCircle(l.face[i], l.face_radius, line, 40, thick);
        label(l.face[i], kNames[i], letter);
    }

    const ImVec2 s0(l.start.x - l.start_half.x, l.start.y - l.start_half.y), s1(l.start.x + l.start_half.x, l.start.y + l.start_half.y);
    draw->AddRectFilled(s0, s1, held & BTN_START ? pressed : fill, l.start_half.y);
    draw->AddRect(s0, s1, line, l.start_half.y, 0, thick);
    label(l.start, "START", 3.5f * l.u);

    // Fast forward: Start's shape with a >> of two triangles, during the story scenes only.
    if (g_fast_forward_shown) {
        const bool forward_held = touch_fast_forward();
        const ImVec2 f0(l.forward.x - l.forward_half.x, l.forward.y - l.forward_half.y);
        const ImVec2 f1(l.forward.x + l.forward_half.x, l.forward.y + l.forward_half.y);
        draw->AddRectFilled(f0, f1, forward_held ? pressed : fill, l.forward_half.y);
        draw->AddRect(f0, f1, line, l.forward_half.y, 0, thick);
        const float half = 1.6f * l.u, width = 2.4f * l.u;
        for (int i = 0; i < 2; i++) {
            const float left = l.forward.x - width + i * width;
            draw->AddTriangleFilled(ImVec2(left, l.forward.y - half), ImVec2(left + width, l.forward.y),
                                    ImVec2(left, l.forward.y + half), text);
        }
    }

    // Rewind: the same shape with a << (fast forward's arrows turned round).
    if (rewind_visible()) {
        const bool rewind_held = touch_rewind();
        const ImVec2 r0(l.rewind.x - l.rewind_half.x, l.rewind.y - l.rewind_half.y);
        const ImVec2 r1(l.rewind.x + l.rewind_half.x, l.rewind.y + l.rewind_half.y);
        draw->AddRectFilled(r0, r1, rewind_held ? pressed : fill, l.rewind_half.y);
        draw->AddRect(r0, r1, line, l.rewind_half.y, 0, thick);
        const float half = 1.6f * l.u, width = 2.4f * l.u;
        for (int i = 0; i < 2; i++) {
            const float right = l.rewind.x + width - i * width;
            draw->AddTriangleFilled(ImVec2(right, l.rewind.y - half), ImVec2(right - width, l.rewind.y),
                                    ImVec2(right, l.rewind.y + half), text);
        }
    }

    // Menu: three bars in a circle.
    draw->AddCircleFilled(l.menu, l.menu_radius, fill, 24);
    draw->AddCircle(l.menu, l.menu_radius, line, 24, thick);
    for (int i = -1; i <= 1; i++) {
        const float y = l.menu.y + i * 0.35f * l.menu_radius, half = 0.5f * l.menu_radius;
        draw->AddLine(ImVec2(l.menu.x - half, y), ImVec2(l.menu.x + half, y), text, thick);
    }
}
