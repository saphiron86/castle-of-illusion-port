// Save Slots (Game > Save Slots in the menu): three slots that save the game's progress by
// themselves at each stage's start, with the New Game / Load Game / No Save screen and the slot
// screens before the options screen. The 68000's part (save_slots.asm) shows what is decided
// here, at the top of the game's main loop.
//
// A save holds the progress a stage start needs (stage, difficulty, score, tries, continues,
// power, items...), not the machine: it is not a save state, and later versions of the port can
// read it. Loading always goes to the start of the stage. A
// Hardcore game's save is deleted when its one try is lost. Saves are kept as
// saves/slotN.save in the settings folder, with a picture of the stage.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

class Bus;

namespace save_slots {

constexpr int kSlots = 3;

// A slot's picture as the slot screens show it, in game pixels (of the 320 x 224 screen).
constexpr int kPictureWidth = 64, kPictureHeight = 48;
struct Shown {
    int slot, x, y;                                 // slot: 0-2
};

struct Picture {
    int width = 0, height = 0;
    std::vector<uint8_t> rgb;
};

extern bool g_on;                                   // the setting (and not skipped for this run)
// Rewind (rewind.h) is running past frames again: nothing is saved meanwhile.
extern bool g_quiet;

// Rewind was let go: when it went back before the stage the slot holds, the next stage start
// saves even if it is that stage (the player reached it again, maybe with more).
void rewound(Bus& bus);

// Where the saves are kept (a folder, with its closing slash; empty: nowhere) and the hash of
// the user's cartridge, which a save belongs to. Reads the slots.
void init(const std::string& folder, uint64_t cartridge);

// At the top of the game's main loop, before the state's routine runs (Bus::each_main_loop).
void main_loop(Bus& bus);

// The game being played (0: none that saves); it is in the machine's RAM, so in save states too.
uint32_t game_id(const Bus& bus);

// A save state has been loaded over the game `before` (game_id): one of another game stops the
// saving for it.
void state_loaded(Bus& bus, uint32_t before);

// The frame just drawn is the one for the stage's picture: pass it to store_picture (RGB rows,
// the game's picture alone; its middle 4:3 is kept).
bool picture_due();
void store_picture(const uint8_t* rgb, int width, int height);

// The pictures the screen now shown has, and each slot's (its number changes when it does).
std::vector<Shown> shown(const Bus& bus);
const Picture& picture(int slot);
unsigned picture_version(int slot);

// Something to tell the player (a save that couldn't be written), once; or nullptr.
const char* notice();

// The screens' drawing, for Time Attack's own screens (time_attack.cpp), which run the same way:
// text and boxes in the map save_slots.asm copies to the planes, Mickey on his swing as the cursor.
namespace screen {
constexpr int kScreen = 0xFF50;                     // byte: the screen shown (6 on: Time Attack's)
constexpr int kCursorY = 0xFF54;                    // word: where Mickey starts on a screen set up
constexpr int kRow = 0xF41E;                        // byte: the row Mickey is on, or going to
constexpr int kMickey = 0xD400;                     // his object
constexpr int kSwingLinks = 21;                     // the objects after his: the swing's chain (SaveLinks + 1)
constexpr int kBoxColumn = 5, kBoxWidth = 34;
constexpr int kGrey = 0x6000;                       // text that can't be chosen
void clear(Bus& bus);                               // nothing on either plane
// Text at a height in game pixels (a multiple of 4), from a column (of 40).
void put(Bus& bus, int y, int column, const std::string& text, int attributes = 0);
void put_centred(Bus& bus, int y, const std::string& text, int attributes = 0);
void box(Bus& bus, int row, int height);            // rows of 8 pixels, kBoxWidth across
void drawn(Bus& bus);                               // the map has changed: copied at the next frame
// Mickey swings to a row, whose height (his feet) is `y`.
void swing_to(Bus& bus, int row, int y);
// Back to the New Game / Load Game / No Save / Time Attack screen, on `row`.
void back_to_first(Bus& bus, int row);
}  // namespace screen

}  // namespace save_slots
