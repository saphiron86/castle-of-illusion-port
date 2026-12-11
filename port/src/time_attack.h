// Time Attack: TIME ATTACK on the New Game / Load Game / No Save screen opens its own menu
// (a stage, a round or the full game; Normal or Hard; Vanilla or Enhanced rules), then a run
// against the clock, its results, and the best times, kept with a replay of each best run.
//
// The clock counts the frames of level play the original game runs, unpaused, from a stage's
// start until it is cleared: the exit reached, or the boss beaten (Mizrabel: her last hit), as
// Boss Rush's clocks do. The scenes, the tally and the walks between stages don't count; a lost
// try's time does. The HUD shows TIME and the run's clock where SCORE is (time_attack.asm, only
// in the Time Attack ROM image). Rewind, save states, the save slots and co-op are off in a run.
//
// The port does the rest at the top of the game's main loop (main_loop), as Save Slots does: the
// screens are drawn the same way (save_slots::screen).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "rewind.h"

class Bus;

namespace time_attack {

// Where records.dat and replays/ are kept (the saves folder, with its closing slash; empty:
// nowhere) and the cartridge's hash, which a replay belongs to.
void init(const std::string& folder, uint64_t cartridge);

// At the top of the game's main loop, before Save Slots' (Bus::each_main_loop).
void main_loop(Bus& bus);

// The first screen's TIME ATTACK: the menu.
void open_menu(Bus& bus);
// Game > Time Attack in the port's menu: the menu at the next main loop, from wherever the game is.
void open_from_menu();
// The Quick Settings in use is Vanilla: the menu's RULES starts at VANILLA when it is opened
// (ENHANCED for Enhanced or Custom). Headless runs keep VANILLA, so tests repeat.
void set_quick_vanilla(bool vanilla);
// Mickey's height on a row of one of Time Attack's screens.
int cursor_y(int screen, int row);

// The machine was switched on or reset: no run, no replay.
void reset();

// A run or a replay is under way (save states, Rewind and co-op are off).
bool active();
// Time Attack's ROM image is wanted (its screens, a run or a replay).
bool rom_wanted();

// The settings a run or a replay plays with, over the player's own: the gameplay ones, and for
// Vanilla rules the graphics enhancements off too.
struct Override {
    bool on = false;
    bool widescreen = false, smooth_swing = false, easy_bounce = false;
    bool vanilla_look = false;
};
Override override_now();

// The cheats are on (main.cpp tells, each frame): a run with any is played but not recorded.
void set_cheats(bool on);
// Testing (--time-attack-keep): runs with cheats keep their records and replays too.
extern bool g_keep_any;

// A run starts with the next frame: main.cpp saves the machine as it is now and the settings in
// use, for its replay, then logs each frame's input (record_input) until it ends.
struct ReplaySettings {
    bool widescreen = false, smooth_swing = false, easy_bounce = false, mdplus = false;
};
bool take_record_request();
void begin_recording(std::vector<uint8_t>&& state, const ReplaySettings& settings);
void record_input(const rewind_log::FrameInput& input);

// WATCH BEST RUN: the replay to play (its machine state and settings); main.cpp loads them,
// then calls begin_replay, and each frame takes replay_input instead of the player's.
struct Replay {
    std::vector<uint8_t> state;
    ReplaySettings settings;
};
bool take_watch_request(Replay& replay);
void begin_replay();
// The next frame's input while a replay plays (nullptr: none, or it has ended).
const rewind_log::FrameInput* replay_input();
// B during a replay: it stops, back to the menu.
void stop_replay();
bool replaying();
// Start during a replay: it pauses (no game frames run) or plays on.
void pause_replay();
bool replay_paused();
// A replay and Rewind: each game frame's tracking is marked as it starts (frame_start); while
// Rewind steps back none is tracked (set_rewinding), and when it ends at frame N the tracking is
// put back as it was at the start of N (rewound).
void frame_start(int frame);
void set_rewinding(bool on);
void rewound(int frame);
// The replay asked for can't be played (main.cpp's reason, told to the player).
void replay_failed(const char* why);

// Testing: the run to play (spec "stage:N", "round:N" (1-6) or "full", then optionally
// ":normal"/":hard" and ":vanilla"/":enhanced"). False: a spec it doesn't know.
bool start_from_command_line(const std::string& spec);
// ... started now (between frames), or its best run's replay watched.
void start_now(Bus& bus);
void watch_now();
// Testing: the results of the last finished run, one line (empty: none yet).
std::string last_results();

// Something to tell the player (a record that couldn't be written, a replay that can't play), once.
const char* notice();

}  // namespace time_attack
