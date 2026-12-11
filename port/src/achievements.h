// Achievements (the menu's Achievements window): twenty-one feats, Bronze to Platinum, each
// unlocked once and kept in saves/achievements.dat. The port watches the game's RAM after each
// game frame (frame); nothing in the game changes.
//
// Rules: cheats, or a stage reached with Debug > Go to stage, unlock nothing for the rest of
// that game (until the title screen). Rewind or loading a save state blocks the feats that ask
// for a clean run (Iron Mouse, Not a Scratch, Hardcore Legend, By a Hair, Any% Mouse) until a
// later stage than the furthest one it was used in. (Iron Mouse also counts every try lost,
// rewound or not; Hardcore has neither Rewind nor save states.)
// Co-op counts, but for Iron Mouse and Not a Scratch. Practice unlocks only its own secret.
// A Time Attack replay unlocks nothing.
//
// Icons are drawn from the player's ROM when the window is first opened (its graphics, colours
// and sprite layouts, as the game draws them): no picture of the game is kept anywhere.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace achievements {

enum Tier { Bronze, Silver, Gold, Platinum };

struct Info {
    const char* key;            // in achievements.dat (never changes)
    const char* name;
    const char* text;           // how to unlock it
    Tier tier;
    bool secret;                // name, text and icon hidden until unlocked
};
const std::vector<Info>& list();

// Where achievements.dat is kept (the saves folder, with its closing slash; empty: nowhere).
void init(const std::string& folder);

// What the game frame just run was played with (main.cpp, after each game frame).
struct Frame {
    bool cheats = false;        // any cheat on
    bool replay = false;        // a Time Attack replay is playing
    bool quiet = false;         // Rewind is running past frames again (save_slots::g_quiet)
};
void frame(const uint8_t* ram, const Frame& f);

// Events from main.cpp.
void debug_skip();              // Debug > Go to stage (or --go-to-stage): this game unlocks nothing
void assisted();                // Rewind stepped back, or a save state was loaded, in a game
void time_attack_full_run();    // a Time Attack Full Run was finished (not a replay)

// Testing (--achievements-test): cheats and Go to stage don't block unlocking.
extern bool g_test;

bool unlocked(int index);
int unlocked_count();
// Keys unlocked so far, in list order (testing: --achievements-print).
std::string unlocked_keys();

// The newest unlock not yet shown (index; -1: none), for the notice. take_sound: the effect to
// play as a notice slides in (one each, unlocks on the same frame too; 0: none).
int take_new_unlock();
uint8_t take_sound();

// The window (F1 > Achievements). The menu draws it with ImGui while it is open.
// make_texture: an RGBA texture (nearest filtering) from pixels; 0 if it can't.
void set_rom(const std::vector<uint8_t>* rom);
void set_texture_maker(std::function<unsigned(const uint8_t* rgba, int w, int h)> make);
void open_window();
bool window_open();
bool window_focused();
void close_window();
void draw_window();
// The unlock notice: slides in at the top right, stays, slides out (drawn every picture).
void draw_notice();

}  // namespace achievements
