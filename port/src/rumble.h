// Controller rumble (Game > Rumble Intensity). Events are found by reading the game's RAM once a
// game frame and the sounds it asked for (Bus::sfx_requests), and stage 4's thunder (storm.cpp);
// nothing in the game is written, patched or timed differently.
//
// - Mickey's own events (a hit, a try lost, a bounce, a spring, a long fall's landing, an enemy
//   beaten with a throw, the raging current, a try, star or gem) are felt by the player
//   concerned; the stage's (the game's own screen shakes, heavy thuds, rolling apples and
//   boulders, boss hits and explosions, the final boss's end, thunder) by both in co-op.
// - Every event plays for some game frames; where several overlap, the strongest counts. Only
//   level play has them, and not the attract demo, nor while paused.
// - Each player's rumble goes to the controller they last used, or none (the keyboard, the
//   touch controls, a TV remote).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

class Bus;

namespace rumble {

// Finding events costs next to nothing, but is skipped when neither this nor a log wants them.
void set_enabled(bool on);

// Once a game frame, as the vertical blank starts (the game has finished the frame's work and
// waits, so RAM is consistent: in co-op, each player's state in its own place).
void frame(Bus& bus);
// A reset or a loaded save state: everything stops, and what the RAM holds now is no news.
void reset();

// --rumble-log FILE: a line for each event, with the game frame and the players who feel it.
bool open_log(const std::string& path);

// Once a picture. `player_pads`: the two players' controllers (0: none). `allowed`: the game is
// in front, with no menu over it and not fast-forwarding; what plays otherwise is dropped.
void output(const SDL_JoystickID player_pads[2], bool allowed, int intensity);
// The slider's test pulse, on every controller that can rumble.
void test_pulse(int intensity);
// Stops every controller at once (the game is quitting or going into the background).
void stop();
// Some connected controller can rumble.
bool available();

}  // namespace rumble
