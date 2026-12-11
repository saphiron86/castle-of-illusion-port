#include "achievements.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>

#include "boss_rush.h"                              // nemesis_decode
#include "stages.h"
#include "touch.h"

#include "imgui.h"
#include "imgui_internal.h"

namespace achievements {

bool g_test = false;

namespace {

// The effect played at an unlock: the game's own sound $C3 (the player's pick).
constexpr uint8_t kUnlockSound = 0xC3;

enum Id {
    FirstSteps, RainbowGem, ForestCleared, ToylandCleared, WellStocked, TwoOfAKind, PracticeMakesPerfect,
    StormWeathered, SweetVictory, ClockStopper, NotAScratch, TreasureHunter, RushSurvivor,
    CastleOfIllusion, TheHardWay, IronMouse, AgainstTheClock, HardcoreLegend, ByAHair, AnyPercentMouse,
    MasterOfIllusion, kCount
};

// Treasure Hunter's target, in points (the score at $FFF22C is a plain long).
constexpr uint32_t kTreasureScore = 300000;
constexpr int kWellStockedItems = 30;

const std::vector<Info> kList = {
    {"first_steps", "First Steps", "Completed the first stage.", Bronze, false},
    {"rainbow_gem", "Rainbow Gem", "Collected your first gem.", Bronze, false},
    {"forest_cleared", "Forest Cleared", "Defeated the Old Oak Tree.", Bronze, false},
    {"toyland_cleared", "Toyland Cleared", "Defeated Jack-in-the-Box.", Bronze, false},
    {"well_stocked", "Well Stocked", "Carried 30 apples or marbles.", Bronze, false},
    {"two_of_a_kind", "Two of a Kind", "Finished a stage in co-op.", Bronze, false},
    {"practice_makes_perfect", "Practice Makes Perfect", "Reached the end of Practice.", Bronze, true},
    {"storm_weathered", "Storm Weathered", "Defeated the Storm Men.", Silver, false},
    {"sweet_victory", "Sweet Victory", "Defeated the Licorice Dragon.", Silver, false},
    {"clock_stopper", "Clock Stopper", "Defeated the Oaf.", Silver, false},
    {"not_a_scratch", "Not a Scratch", "Defeated a boss without losing power.", Silver, false},
    {"treasure_hunter", "Treasure Hunter", "Scored 300,000 points in one game.", Silver, false},
    {"rush_survivor", "Rush Survivor", "Finished Boss Rush.", Silver, false},
    {"castle_of_illusion", "Castle of Illusion", "Defeated Mizrabel.", Gold, false},
    {"the_hard_way", "The Hard Way", "Defeated Mizrabel on Hard.", Gold, false},
    {"iron_mouse", "Iron Mouse", "Finished the game without losing a try.", Gold, false},
    {"against_the_clock", "Against the Clock", "Finished a Full Run in Time Attack.", Gold, false},
    {"hardcore_legend", "Hardcore Legend", "Finished the game on Hardcore.", Gold, false},
    {"by_a_hair", "By a Hair", "Defeated Mizrabel with one power star left.", Gold, true},
    {"any_percent_mouse", "Any% Mouse", "Jumped the pit past the Turn Back sign.", Gold, true},
    {"master_of_illusion", "Master of Illusion", "Earned every other achievement.", Platinum, false},
};
static_assert(kCount == 21);

// ---- Saving ----
std::string g_folder;
int64_t g_when[kCount] = {};                        // unlock time (Unix seconds); 0: locked

std::filesystem::path file_path() { return std::filesystem::u8path(g_folder + "achievements.dat"); }

// achievements.dat: "COIA", the format (2), the install's ID (8 bytes, little-endian: random, made
// with the first file; for online statistics later), the list's length (4 bytes), the list
// scrambled, and an 8-byte seal over the ID and the list. The list is text, one "<key> <unix time>"
// line per unlock; keys the port doesn't know (a later version's) are kept.
// The scrambling and the seal only make the file not worth editing by hand: the port's source is
// open, so anyone determined can write one. A file whose seal doesn't match is set aside as
// achievements.dat.invalid and the list starts empty. The first builds' plain-text file
// ("COI achievements 1") is read and rewritten in this format.
std::vector<std::string> g_unknown_lines;
uint64_t g_install = 0;

constexpr char kMagic[4] = {'C', 'O', 'I', 'A'};
constexpr uint8_t kFormat = 2;
constexpr size_t kHeader = 4 + 1 + 8 + 4, kSealSize = 8;
constexpr uint64_t kScrambleKey = 0x6D3A1F0C59E24B87ull, kSealKey = 0xB4127E9D03C6A55Full;

uint64_t mix(uint64_t z)                            // splitmix64's finaliser
{
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

void scramble(std::string& s, uint64_t id)          // (its own inverse)
{
    uint64_t key = id ^ kScrambleKey;
    for (size_t i = 0; i < s.size(); i++) {
        if (i % 8 == 0)
            key = mix(key);
        s[i] = (char)(s[i] ^ (uint8_t)(key >> (8 * (i % 8))));
    }
}

uint64_t seal(const std::string& list, uint64_t id)
{
    uint64_t h = mix(id ^ kSealKey);
    for (unsigned char c : list)
        h = mix(h ^ c);
    return h;
}

uint64_t new_install_id()
{
    std::random_device rd;
    uint64_t id = (uint64_t)rd() << 32 ^ rd();
    id = mix(id ^ (uint64_t)std::time(nullptr));
    return id ? id : 1;
}

void put_le(std::string& s, uint64_t v, int bytes)
{
    for (int i = 0; i < bytes; i++)
        s += (char)(uint8_t)(v >> (8 * i));
}

uint64_t get_le(const std::string& s, size_t at, int bytes)
{
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++)
        v |= (uint64_t)(uint8_t)s[at + i] << (8 * i);
    return v;
}

void read_list(const std::string& text)
{
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        std::istringstream in(line);
        std::string key;
        long long when = 0;
        if (!(in >> key >> when))
            continue;
        bool known = false;
        for (int i = 0; i < kCount; i++)
            if (key == kList[i].key) {
                g_when[i] = std::max<int64_t>(when, 1);
                known = true;
            }
        if (!known)
            g_unknown_lines.push_back(line);
    }
}

bool save();

void load()
{
    std::fill(std::begin(g_when), std::end(g_when), 0);
    g_unknown_lines.clear();
    g_install = 0;
    if (g_folder.empty())
        return;
    std::string data;
    {
        std::ifstream f(file_path(), std::ios::binary);
        if (f)
            data.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    if (data.empty()) {
        g_install = new_install_id();               // (written with the first unlock)
        return;
    }
    if (data.rfind("COI achievements 1", 0) == 0) { // the first builds' plain text
        read_list(data.substr(data.find('\n') + 1));
        g_install = new_install_id();
        save();
        return;
    }
    if (data.size() >= kHeader + kSealSize && data.compare(0, 4, kMagic, 4) == 0 && (uint8_t)data[4] == kFormat) {
        const uint64_t id = get_le(data, 5, 8);
        const size_t length = (size_t)get_le(data, 13, 4);
        if (data.size() == kHeader + length + kSealSize) {
            std::string list = data.substr(kHeader, length);
            scramble(list, id);
            if (seal(list, id) == get_le(data, kHeader + length, 8)) {
                read_list(list);
                g_install = id;
                return;
            }
        }
    }
    // Damaged or edited: set aside (not deleted), and start again.
    std::error_code ec;
    std::filesystem::path invalid = file_path();
    invalid += ".invalid";
    std::filesystem::remove(invalid, ec);
    std::filesystem::rename(file_path(), invalid, ec);
    std::fprintf(stderr, "achievements.dat is not valid: set aside as achievements.dat.invalid\n");
    g_install = new_install_id();
}

// Written to a new file, then renamed over the old one: a crash mid-write leaves the old file.
bool save()
{
    if (g_folder.empty())
        return false;
    if (!g_install)
        g_install = new_install_id();
    std::string list;
    for (int i = 0; i < kCount; i++)
        if (g_when[i])
            list += std::string(kList[i].key) + ' ' + std::to_string((long long)g_when[i]) + '\n';
    for (const std::string& line : g_unknown_lines)
        list += line + '\n';
    std::string data(kMagic, 4);
    data += (char)kFormat;
    put_le(data, g_install, 8);
    put_le(data, list.size(), 4);
    const uint64_t check = seal(list, g_install);
    scramble(list, g_install);
    data += list;
    put_le(data, check, 8);

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(g_folder), ec);
    const std::filesystem::path path = file_path();
    std::filesystem::path temp = path;
    temp += ".new";
    {
        std::ofstream f(temp, std::ios::binary | std::ios::trunc);
        f.write(data.data(), (std::streamsize)data.size());
        f.flush();
        if (!f) {
            f.close();
            std::filesystem::remove(temp, ec);
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

// ---- Unlocking ----
std::vector<int> g_new;                             // unlocks not yet shown
int g_sounds = 0;                                   // chimes due: one as each notice slides in

void unlock(int id)
{
    if (g_when[id])
        return;
    g_when[id] = std::max<int64_t>((int64_t)std::time(nullptr), 1);
    std::printf("Achievement unlocked: %s\n", kList[id].key);
    g_new.push_back(id);
    bool all = true;
    for (int i = 0; i < kCount; i++)
        all &= i == MasterOfIllusion || g_when[i] != 0;
    if (all && !g_when[MasterOfIllusion]) {
        g_when[MasterOfIllusion] = g_when[id];
        std::printf("Achievement unlocked: %s\n", kList[MasterOfIllusion].key);
        g_new.push_back(MasterOfIllusion);
    }
    if (!save())
        std::fprintf(stderr, "Could not write %s\n", file_path().u8string().c_str());
}

// ---- The game being played ----
// From a level start ($0C) to the title screen. Its flags decide what it may unlock.
struct Game {
    bool on = false;
    bool fresh = false;                             // began at stage 1 as a new game
    bool blocked = false;                           // cheats or Go to stage: unlocks nothing
    // Rewind or a save state used: the clean-run feats wait for a stage after the furthest one it
    // was used in (so rewinding back into an earlier stage doesn't clear it).
    int assist_stage = 0;                           // 0: none
    bool assist_new = false;                        // (the stage it was used in: known next frame)
    bool assisted() const { return assist_stage != 0 || assist_new; }
    bool coop = false;                              // Player 2 played in it
    bool try_lost = false, continued = false;
    int stage = 0;                                  // the stage being played (1-28)
    bool exit_seen = false;                         // its exit countdown ran (an exit, or a death)
    bool boss_armed = false, gem_armed = false, miz_armed = false;
    bool hurt = false;                              // this try at the boss lost power
    bool coop_fight = false;                        // ... with Player 2 in it
    bool on_sign_cliff = false;                     // stage 4: Mickey stood on the cliff by the Turn Back sign
    int power = 0, tries = 0, continues = 0;
};
Game g_game;
bool g_skip_pending = false;                        // Go to stage: the game it starts is blocked
bool g_assist_pending = false;                      // a state loaded at the title: the game it starts is assisted
bool g_was_title = true;

uint16_t word(const uint8_t* ram, int a) { return (uint16_t)(ram[a] << 8 | ram[a + 1]); }
uint32_t long_at(const uint8_t* ram, int a) { return (uint32_t)word(ram, a) << 16 | word(ram, a + 2); }

constexpr int kState = 0xF300, kStageIndex = 0xFF42, kLevel = 0xFF44, kDifficulty = 0xFF0D;
constexpr int kScore = 0xF22C, kItems = 0xF320, kPower = 0xF322, kTries = 0xF324;
constexpr int kExitCountdown = 0xF340, kGemTaken = 0xF44F, kBossDefeated = 0xF451, kBegun = 0xF415;
constexpr int kMizrabelDown = 0xFF1F, kBossRush = 0xFF1E, kHardcore = 0xFF29, kContinues = 0xFF40;
constexpr int kCoop = 0xFC00, kScreen = 0xFF50;
constexpr int kNormal = 0, kHard = 1, kPractice = 2;
constexpr int kMickeyX = 0xDC10, kMickeyY = 0xDC14;    // (Y: his feet)

// Any% Mouse: stage 4's bottomless pit past the Turn Back sign, jumped from the sign's cliff (its top
// at Y 368, its edge at X 1664) to the lower one across (from X 1824, top at Y 432). The usual way
// over is high up, bouncing off the ghosts: going up there doesn't count.
constexpr int kSignCliffLeft = 1520, kSignCliffEdge = 1664, kSignCliffTop = 368;
constexpr int kFarCliff = 1824, kFarCliffTop = 432;
constexpr int kGhostHeight = 240;                   // Mickey above this (a smaller Y): the ghosts' way

bool boss_stage(int stage) { return stage == 5 || stage == 9 || stage == 13 || stage == 23 || stage == 27 || stage == 28; }

// What this game may unlock now.
bool may(int id, const uint8_t* ram)
{
    if (g_test)
        return true;
    if (g_game.blocked)
        return false;
    if (ram[kDifficulty] == kPractice)
        return id == PracticeMakesPerfect;
    return true;
}

void try_unlock(int id, const uint8_t* ram)
{
    if (!g_when[id] && may(id, ram))
        unlock(id);
}

void boss_beaten(int stage, const uint8_t* ram)
{
    switch (stage) {
    case 5: try_unlock(ForestCleared, ram); break;
    case 9: try_unlock(ToylandCleared, ram); break;
    case 13: try_unlock(StormWeathered, ram); break;
    case 23: try_unlock(SweetVictory, ram); break;
    case 27: try_unlock(ClockStopper, ram); break;
    default: break;
    }
    if (!g_game.hurt && !g_game.coop_fight && !g_game.assisted())
        try_unlock(NotAScratch, ram);
    if (stage == kStageCount) {
        try_unlock(CastleOfIllusion, ram);
        if (ram[kDifficulty] == kHard)
            try_unlock(TheHardWay, ram);
        if (ram[kBossRush])
            try_unlock(RushSurvivor, ram);
        const bool clean = !g_game.assisted();
        if (clean && word(ram, kPower) == 1)
            try_unlock(ByAHair, ram);
        if (clean && ram[kHardcore])
            try_unlock(HardcoreLegend, ram);
        if (clean && g_game.fresh && !g_game.try_lost && !g_game.continued && !g_game.coop && !ram[kBossRush])
            try_unlock(IronMouse, ram);
    }
}

void stage_cleared(int stage, const uint8_t* ram)
{
    if (stage == 1)
        try_unlock(FirstSteps, ram);
    if (ram[kCoop])
        try_unlock(TwoOfAKind, ram);
}

}  // namespace

const std::vector<Info>& list() { return kList; }

void init(const std::string& folder)
{
    g_folder = folder;
    load();
}

void debug_skip()
{
    if (g_game.on)
        g_game.blocked = true;
    else
        g_skip_pending = true;                      // (the jump from the title is taken a little later)
}

void assisted()
{
    if (g_game.on) {
        g_game.assist_new = true;
        g_game.assist_stage = std::max(g_game.assist_stage, g_game.stage);
    } else
        g_assist_pending = true;
}

void time_attack_full_run()
{
    if (!g_game.blocked || g_test)
        if (!g_when[AgainstTheClock])
            unlock(AgainstTheClock);
}

void frame(const uint8_t* ram, const Frame& f)
{
    if (f.replay || f.quiet)
        return;
    const int state = word(ram, kState);
    const bool title = state <= 0x06 || ((state == 0x08 || state == 0x0A) && ram[kScreen] <= 5);
    if (title) {
        g_game = Game{};
        g_was_title = true;
        g_assist_pending = false;
        return;
    }
    const bool level = state == 0x0C || state == 0x0E;
    if (level && !g_game.on) {                      // a game starts (or a state loaded into one)
        g_game = Game{};
        g_game.on = true;
        g_game.fresh = state == 0x0C && g_was_title && !g_assist_pending && stage_number(word(ram, kStageIndex)) == 1
                       && ram[kBegun] == 0;
        g_game.blocked = g_skip_pending;
        g_game.assist_new = g_assist_pending;
        g_skip_pending = g_assist_pending = false;
        g_game.tries = word(ram, kTries);
        g_game.continues = ram[kContinues];
        g_was_title = false;
    }
    if (!g_game.on)
        return;
    if (f.cheats)
        g_game.blocked = true;
    if (ram[kCoop])
        g_game.coop = g_game.coop_fight = true;

    // Tries and continues used (a try's loss shows at once; extra tries raise the count).
    const int tries = word(ram, kTries), continues = ram[kContinues];
    if (tries < g_game.tries)
        g_game.try_lost = true;
    if (continues < g_game.continues)
        g_game.continued = true;
    g_game.tries = tries;
    g_game.continues = continues;

    const int stage = stage_number(word(ram, kStageIndex));
    if (level && stage != 0) {
        if (g_game.assist_new) {
            g_game.assist_stage = std::max(g_game.assist_stage, stage);
            g_game.assist_new = false;
        } else if (g_game.assist_stage && stage > g_game.assist_stage) {
            g_game.assist_stage = 0;                // on to a later stage: clean again
        }
    }
    if (level && stage != 0 && stage != g_game.stage) {
        // A new stage: the one before was cleared if its exit ran or its boss fell.
        if (g_game.stage != 0 && g_game.exit_seen)
            stage_cleared(g_game.stage, ram);
        g_game.stage = stage;
        g_game.exit_seen = false;
        g_game.boss_armed = g_game.gem_armed = g_game.miz_armed = false;
        g_game.hurt = false;
        g_game.coop_fight = ram[kCoop] != 0;
        g_game.power = word(ram, kPower);
        g_game.on_sign_cliff = false;
    }
    if (state == 0x0C) {                            // a try starts (again)
        g_game.on_sign_cliff = false;
        g_game.boss_armed = g_game.gem_armed = g_game.miz_armed = false;
        g_game.hurt = false;
        g_game.coop_fight = ram[kCoop] != 0;
        g_game.power = word(ram, kPower);
    }
    if (state == 0x0E && stage != 0) {
        const int power = word(ram, kPower);
        if (power < g_game.power)
            g_game.hurt = true;
        g_game.power = power;
        if (word(ram, kExitCountdown))
            g_game.exit_seen = true;
        // The flags may still be up from before at a level start: each counts once it has been
        // seen down in this stage.
        if (!ram[kGemTaken])
            g_game.gem_armed = true;
        else if (g_game.gem_armed) {
            g_game.gem_armed = false;
            try_unlock(RainbowGem, ram);
        }
        if (boss_stage(stage) && stage != kStageCount) {
            if (!ram[kBossDefeated])
                g_game.boss_armed = true;
            else if (g_game.boss_armed) {
                g_game.boss_armed = false;
                g_game.exit_seen = true;
                boss_beaten(stage, ram);
            }
        }
        if (stage == kStageCount) {
            if (!ram[kMizrabelDown])
                g_game.miz_armed = true;
            else if (g_game.miz_armed) {
                g_game.miz_armed = false;
                boss_beaten(stage, ram);
            }
        }
        if (stage == 4) {
            const int x = word(ram, kMickeyX), y = word(ram, kMickeyY);
            if (x >= kSignCliffLeft && x < kSignCliffEdge && std::abs(y - kSignCliffTop) <= 8)
                g_game.on_sign_cliff = true;
            else if (y < kGhostHeight)
                g_game.on_sign_cliff = false;
            else if (g_game.on_sign_cliff && x >= kFarCliff + 4 && std::abs(y - kFarCliffTop) <= 8) {
                g_game.on_sign_cliff = false;
                if (!g_game.assisted())
                    try_unlock(AnyPercentMouse, ram);
            }
        }
        if (word(ram, kItems) >= kWellStockedItems)
            try_unlock(WellStocked, ram);
        if (long_at(ram, kScore) >= kTreasureScore)
            try_unlock(TreasureHunter, ram);
    }
    // Practice ends with the castle seen from outside, after Toyland (the scene for level 3).
    if (state == 0x22 && ram[kDifficulty] == kPractice && word(ram, kLevel) == 3)
        try_unlock(PracticeMakesPerfect, ram);
}

bool unlocked(int index) { return index >= 0 && index < kCount && g_when[index] != 0; }

int unlocked_count() { return (int)std::count_if(std::begin(g_when), std::end(g_when), [](int64_t w) { return w != 0; }); }

std::string unlocked_keys()
{
    std::string s;
    for (int i = 0; i < kCount; i++)
        if (g_when[i])
            s += std::string(s.empty() ? "" : " ") + kList[i].key;
    return s;
}

int take_new_unlock()
{
    if (g_new.empty())
        return -1;
    const int id = g_new.front();
    g_new.erase(g_new.begin());
    return id;
}

uint8_t take_sound()
{
    if (!g_sounds)
        return 0;
    g_sounds--;
    return kUnlockSound;
}

// ---- Icons, drawn from the ROM ----
namespace {

const std::vector<uint8_t>* g_rom = nullptr;
std::function<unsigned(const uint8_t*, int, int)> g_make_texture;

struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;                       // RGBA, 0: clear
    uint32_t& at(int x, int y) { return px[(size_t)y * w + x]; }
};

// Where a sprite's graphics are in the ROM: the game's graphics-set entries (Nemesis data
// decoded to a VRAM address), a palette list (LoadPalette's, $00CF3E), and its sprite layout
// (mapping table, animation and frame, tile base), as the stage the sprite is in loads them.
// Mickey's frames name their own tiles (the table at $016B80, 32 tiles each at VRAM $0800).
struct Sprite {
    uint16_t vram;
    uint32_t nemesis;                               // 0: Mickey's own tiles
    uint32_t palette;
    uint32_t mapping;
    uint16_t base;
    int anim, frame;
};
constexpr Sprite kDoor = {0x0C00, 0x014980, 0x068D04, 0x06A28A, 0x0000, 0, 0};
constexpr Sprite kGem = {0xB800, 0x06D210, 0x069396, 0x069E22, 0xA5C0, 0, 0};
constexpr Sprite kOakTree = {0x7800, 0x053BA2, 0x069396, 0x055476, 0x23C0, 3, 0};
constexpr Sprite kJack = {0x7800, 0x0544B0, 0x0693B4, 0x0555FC, 0x23C0, 5, 0};
constexpr Sprite kStormMan = {0x7800, 0x052F66, 0x06942C, 0x055542, 0x23C0, 0, 0};
constexpr Sprite kDragon = {0x7800, 0x0557B4, 0x06944A, 0x057A08, 0xA3C0, 0, 3};
constexpr Sprite kOaf = {0x82E0, 0x05692C, 0x0694A4, 0x057B0C, 0x2417, 6, 0};
constexpr Sprite kMizrabel = {0x6000, 0x051CAE, 0x0694C2, 0x0550CE, 0xA300, 2, 0};
constexpr Sprite kTry = {0x0C00, 0x014980, 0x068D04, 0x06A100, 0x0000, 4, 0};
constexpr Sprite kStar = {0x0C00, 0x014980, 0x068D04, 0x06A100, 0x0000, 5, 0};
constexpr Sprite kBag = {0x0C00, 0x014980, 0x068D04, 0x06A100, 0x0000, 3, 0};
constexpr Sprite kApple = {0xB800, 0x06D210, 0x068D04, 0x06A100, 0x0000, 0, 0};
constexpr Sprite kExit = {0x0C00, 0x014980, 0x068D04, 0x069DCE, 0x8000, 0, 0};
constexpr Sprite kCandle = {0x0C00, 0x014980, 0x068D04, 0x06A100, 0x0000, 2, 0};
constexpr Sprite kMarble = {0x0C00, 0x014980, 0x068D04, 0x06A100, 0x0000, 1, 0};
constexpr Sprite kGhost = {0x8240, 0x05A80C, 0x069378, 0x05CAB2, 0xA412, 40, 0};
constexpr Sprite kMickeyMinnie = {0x6DE0, 0x0659BE, 0x068D04, 0x066704, 0x836F, 21, 0};
constexpr Sprite kMickey = {0, 0, 0x068D04, 0x021A56, 0x0040, 0, 0};
constexpr Sprite kMickeyRunning = {0, 0, 0x068D04, 0x021A56, 0x0040, 24, 4};
constexpr uint32_t kMickeyArt = 0x016B80;

int rom_byte(uint32_t a) { return a < g_rom->size() ? (*g_rom)[a] : 0; }
int rom_word(uint32_t a) { return rom_byte(a) << 8 | rom_byte(a + 1); }
uint32_t rom_long(uint32_t a) { return (uint32_t)rom_word(a) << 16 | (uint32_t)rom_word(a + 2); }
int s8(int v) { return v & 0x80 ? v - 256 : v; }

// The sprite drawn as the game's DrawObject does; p2: Mickey's shorts in Player 2's blue.
Image draw_sprite(const Sprite& s, bool p2 = false)
{
    Image img;
    if (!g_rom || g_rom->size() < 0x80000)
        return img;
    std::vector<uint8_t> vram(0x10000, 0);
    if (s.nemesis) {
        const std::vector<uint8_t> tiles = nemesis_decode(*g_rom, s.nemesis);
        for (size_t i = 0; i < tiles.size() && s.vram + i < vram.size(); i++)
            vram[s.vram + i] = tiles[i];
    }
    uint16_t colours[64] = {};
    for (int i = 0; i < 80; i++) {                  // LoadPalette's list
        const int w = rom_word(s.palette + i * 2);
        colours[((w >> 12) & 0xF) | (w & 0x10) | ((w & 0x100) >> 3)] = (uint16_t)(w & 0xEEE);
        if (w & 1)
            break;
    }
    // The animation's frame: its header (count, delay), then frame words (bit 15: mirrored).
    const uint32_t anim = s.mapping + rom_word(s.mapping + s.anim * 2);
    const int fw = rom_word(anim + 2 + s.frame * 2);
    const uint32_t frame = anim + (fw & 0x7FFF);
    const bool mirrored = fw & 0x8000;
    const int n = rom_byte(frame);
    if (n & 0x80 || n > 40)
        return img;
    const int art = rom_byte(frame + 5);
    if (!s.nemesis && art) {
        const uint32_t src = rom_long(kMickeyArt + (art - 1) * 4);
        for (int i = 0; i < 0x400; i++)
            vram[0x800 + i] = (uint8_t)rom_byte(src + i);
    }
    struct Piece { int x, y, w, h, tile; };
    std::vector<Piece> pieces;
    int left = 1 << 20, top = 1 << 20, right = -(1 << 20), bottom = -(1 << 20);
    for (int i = 0; i <= n; i++) {
        const uint32_t p = frame + 6 + i * 5;
        const int size = rom_byte(p + 1);
        Piece pc{s8(rom_byte(p + 4)), s8(rom_byte(p)), ((size >> 2) & 3) + 1, (size & 3) + 1, (rom_word(p + 2) + s.base) & 0xFFFF};
        if (mirrored) {
            pc.tile ^= 0x0800;
            pc.x = s8((-(rom_byte(p + 4) + ((size * 2 + 8) & 0xF8))) & 0xFF);
        }
        pieces.push_back(pc);
        left = std::min(left, pc.x), top = std::min(top, pc.y);
        right = std::max(right, pc.x + pc.w * 8), bottom = std::max(bottom, pc.y + pc.h * 8);
    }
    if (pieces.empty() || right - left > 256 || bottom - top > 256)
        return img;
    img.w = right - left, img.h = bottom - top;
    img.px.assign((size_t)img.w * img.h, 0);
    for (auto it = pieces.rbegin(); it != pieces.rend(); ++it) {    // the first piece is in front
        const Piece& pc = *it;
        const int index = pc.tile & 0x7FF, line = (pc.tile >> 13) & 3;
        const bool hflip = pc.tile & 0x0800, vflip = pc.tile & 0x1000;
        for (int cx = 0; cx < pc.w; cx++)
            for (int cy = 0; cy < pc.h; cy++) {
                const int t = (index + cx * pc.h + cy) & 0x7FF;
                const int sx = hflip ? pc.w - 1 - cx : cx, sy = vflip ? pc.h - 1 - cy : cy;
                for (int py = 0; py < 8; py++)
                    for (int px = 0; px < 8; px++) {
                        const int fx = hflip ? 7 - px : px, fy = vflip ? 7 - py : py;
                        const uint8_t byte = vram[(t * 32 + fy * 4 + fx / 2) & 0xFFFF];
                        const int v = fx & 1 ? byte & 15 : byte >> 4;
                        if (!v)
                            continue;
                        const int X = pc.x + sx * 8 + px - left, Y = pc.y + sy * 8 + py - top;
                        int c = colours[line * 16 + v];
                        int r = (c >> 1) & 7, g = (c >> 5) & 7, b = (c >> 9) & 7;
                        // Co-op's Player 2: Mickey's reds (line 0, 7-9) with red and blue swapped,
                        // on his shorts (the lower part; his tongue keeps its red).
                        if (p2 && line == 0 && v >= 7 && v <= 9 && Y * 5 >= img.h * 2)
                            std::swap(r, b);
                        img.at(X, Y) = 0xFF000000u | (uint32_t)(b * 255 / 7) << 16 | (uint32_t)(g * 255 / 7) << 8 | (uint32_t)(r * 255 / 7);
                    }
            }
    }
    return img;
}

Image crop(const Image& s, int x0, int y0, int w, int h)
{
    Image o;
    o.w = std::max(0, w), o.h = std::max(0, h);
    o.px.assign((size_t)o.w * o.h, 0);
    for (int y = 0; y < o.h; y++)
        for (int x = 0; x < o.w; x++) {
            const int sx = x0 + x, sy = y0 + y;
            if (sx >= 0 && sy >= 0 && sx < s.w && sy < s.h)
                o.at(x, y) = s.px[(size_t)sy * s.w + sx];
        }
    return o;
}

Image trim(const Image& s)
{
    int l = s.w, t = s.h, r = -1, b = -1;
    for (int y = 0; y < s.h; y++)
        for (int x = 0; x < s.w; x++)
            if (s.px[(size_t)y * s.w + x])
                l = std::min(l, x), t = std::min(t, y), r = std::max(r, x), b = std::max(b, y);
    return r < 0 ? Image{} : crop(s, l, t, r - l + 1, b - t + 1);
}

// Scaled into a size x size square, centred: whole-pixel steps up, nearest pixels down.
Image fit(const Image& src, int size)
{
    Image o;
    o.w = o.h = size;
    o.px.assign((size_t)size * size, 0);
    const Image s = trim(src);
    if (!s.w)
        return o;
    double scale = (double)size / std::max(s.w, s.h);
    if (scale >= 1)
        scale = std::floor(scale);
    const int w = std::max(1, (int)(s.w * scale)), h = std::max(1, (int)(s.h * scale));
    const int ox = (size - w) / 2, oy = (size - h) / 2;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            o.at(ox + x, oy + y) = s.px[(size_t)std::min(s.h - 1, (int)(y / scale)) * s.w + std::min(s.w - 1, (int)(x / scale))];
    return o;
}

// The sprite at its own size, centred in a square with a pixel's margin: the texture is drawn
// to fill the icon's frame (nearest pixels), so small sprites aren't left small.
Image square(const Image& src)
{
    const Image s = trim(src);
    const int size = std::max(s.w, s.h) + 2;
    return crop(s, (s.w - size) / 2, (s.h - size) / 2, size, size);
}

void paste(Image& dst, const Image& src, int x0, int y0)
{
    for (int y = 0; y < src.h; y++)
        for (int x = 0; x < src.w; x++) {
            const uint32_t c = src.px[(size_t)y * src.w + x];
            const int X = x0 + x, Y = y0 + y;
            if (c && X >= 0 && Y >= 0 && X < dst.w && Y < dst.h)
                dst.at(X, Y) = c;
        }
}

constexpr int kIcon = 48;                           // icon pixels (drawn larger on screen)

Image icon_for(int id)
{
    switch (id) {
    case FirstSteps: return square(draw_sprite(kDoor));
    case RainbowGem: return square(draw_sprite(kGem));
    case ForestCleared: return square(draw_sprite(kOakTree));
    case ToylandCleared: return square(draw_sprite(kJack));
    case WellStocked: return square(draw_sprite(kApple));
    case PracticeMakesPerfect: return square(draw_sprite(kMarble));
    case StormWeathered: return square(draw_sprite(kStormMan));
    case SweetVictory: return square(draw_sprite(kDragon));
    case ClockStopper: return square(draw_sprite(kOaf));
    case NotAScratch: case ByAHair: return square(draw_sprite(kStar));
    case TreasureHunter: return square(draw_sprite(kBag));
    case IronMouse: return square(draw_sprite(kTry));
    case AgainstTheClock: return square(draw_sprite(kExit));
    case HardcoreLegend: return square(draw_sprite(kCandle));
    case AnyPercentMouse: return square(draw_sprite(kGhost));
    case TheHardWay: return square(draw_sprite(kMickeyRunning));
    case MasterOfIllusion: return square(draw_sprite(kMickeyMinnie));
    case CastleOfIllusion: {                        // her head and shoulders
        const Image m = trim(draw_sprite(kMizrabel));
        return square(crop(m, m.w / 2 - 26, 0, 52, 52));
    }
    case RushSurvivor: {                            // four of the bosses
        Image o;
        o.w = o.h = kIcon;
        o.px.assign((size_t)kIcon * kIcon, 0);
        const Image m = trim(draw_sprite(kMizrabel));
        const Image faces[4] = {draw_sprite(kOakTree), draw_sprite(kJack), draw_sprite(kDragon), crop(m, m.w / 2 - 26, 0, 52, 52)};
        for (int i = 0; i < 4; i++)
            paste(o, fit(faces[i], kIcon / 2), (i % 2) * kIcon / 2, (i / 2) * kIcon / 2);
        return o;
    }
    case TwoOfAKind: {                              // Mickey and Player 2, a + between
        const Image a = trim(draw_sprite(kMickey)), b = trim(draw_sprite(kMickey, true));
        constexpr int kGap = 11;
        Image pair;
        pair.w = a.w + b.w + kGap;
        pair.h = std::max(a.h, b.h);
        pair.px.assign((size_t)pair.w * pair.h, 0);
        paste(pair, a, 0, pair.h - a.h);
        paste(pair, b, a.w + kGap, pair.h - b.h);
        const int cx = a.w + kGap / 2, cy = pair.h / 2;     // (the + in the gap, in white)
        for (int d = -4; d <= 4; d++)                       // (two pixels thick)
            for (int t = 0; t <= 1; t++)
                pair.at(cx + d, cy + t) = pair.at(cx + t, cy + d) = 0xFFFFFFFFu;
        return square(pair);
    }
    default: return Image{};
    }
}

struct Icon {
    unsigned colour = 0, grey = 0;
};
Icon g_icons[kCount];
bool g_icons_made = false;

void make_icons()
{
    g_icons_made = true;
    if (!g_make_texture || !g_rom)
        return;
    for (int i = 0; i < kCount; i++) {
        Image img = icon_for(i);
        if (img.px.empty())
            continue;
        g_icons[i].colour = g_make_texture(reinterpret_cast<const uint8_t*>(img.px.data()), img.w, img.h);
        for (uint32_t& c : img.px) {                // locked: grey and dim
            if (!c)
                continue;
            const int r = c & 0xFF, g = (c >> 8) & 0xFF, b = (c >> 16) & 0xFF;
            const int l = (r * 30 + g * 59 + b * 11) / 100 * 55 / 100 + 20;
            c = 0xFF000000u | (uint32_t)l << 16 | (uint32_t)l << 8 | (uint32_t)l;
        }
        g_icons[i].grey = g_make_texture(reinterpret_cast<const uint8_t*>(img.px.data()), img.w, img.h);
    }
}

// ---- The window ----
bool g_window = false;
bool g_focus = false;
constexpr const char* kWindowName = "Achievements";

const ImVec4 kTierColour[4] = {
    {0.80f, 0.50f, 0.20f, 1.0f},                    // Bronze
    {0.75f, 0.78f, 0.82f, 1.0f},                    // Silver
    {0.94f, 0.77f, 0.24f, 1.0f},                    // Gold
    {0.63f, 0.90f, 1.00f, 1.0f},                    // Platinum
};
const char* const kTierName[4] = {"Bronze", "Silver", "Gold", "Platinum"};

ImU32 dim(ImVec4 c, float f) { return ImGui::GetColorU32(ImVec4(c.x * f, c.y * f, c.z * f, 1.0f)); }

// One achievement's row: its icon in a frame of its tier's colour, name, how to unlock it, and
// Unlocked or Locked on the right.
void row(int id, float width)
{
    const Info& a = kList[id];
    const bool got = g_when[id] != 0;
    const bool hidden = !got && a.secret;
    const bool hide_icon = hidden || (!got && a.tier == Platinum);
    const float font = ImGui::GetFontSize();
    const float icon = std::round(font * 2.4f), border = std::max(2.0f, std::round(font * 0.14f));
    const float height = icon + border * 2 + font * 0.5f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    if (id % 2)
        dl->AddRectFilled(p, ImVec2(p.x + width, p.y + height), ImGui::GetColorU32(ImVec4(1, 1, 1, 0.03f)));
    const ImVec2 box(p.x + font * 0.3f, p.y + font * 0.25f);
    const ImVec2 box_end(box.x + icon + border * 2, box.y + icon + border * 2);
    dl->AddRectFilled(box, box_end, ImGui::GetColorU32(ImVec4(0.12f, 0.13f, 0.16f, 1.0f)));
    dl->AddRect(box, box_end, hidden ? dim(ImVec4(0.5f, 0.5f, 0.55f, 1), 0.8f) : dim(kTierColour[a.tier], got ? 1.0f : 0.45f), 0.0f, 0, border);
    const ImVec2 in(box.x + border, box.y + border), in_end(box_end.x - border, box_end.y - border);
    const unsigned tex = got ? g_icons[id].colour : g_icons[id].grey;
    if (!hide_icon && tex)
        dl->AddImage((ImTextureID)tex, in, in_end);
    else {
        const char* q = "?";
        const ImVec2 qs = ImGui::CalcTextSize(q);
        dl->AddText(ImVec2((in.x + in_end.x - qs.x) / 2, (in.y + in_end.y - qs.y) / 2), ImGui::GetColorU32(ImVec4(0.6f, 0.6f, 0.62f, 1)), q);
    }
    const float text_x = box_end.x + font * 0.7f;
    const char* status = got ? "Unlocked" : "Locked";
    const float status_w = ImGui::CalcTextSize(status).x;
    const ImVec4 name_colour = got ? ImVec4(1.0f, 0.86f, 0.47f, 1) : ImVec4(0.65f, 0.65f, 0.66f, 1);
    const ImVec4 text_colour = got ? ImVec4(0.78f, 0.78f, 0.80f, 1) : ImVec4(0.50f, 0.50f, 0.52f, 1);
    dl->AddText(ImVec2(text_x, box.y + border), ImGui::GetColorU32(name_colour), hidden ? "???" : a.name);
    dl->PushClipRect(ImVec2(text_x, p.y), ImVec2(p.x + width - status_w - font, p.y + height), true);
    dl->AddText(ImVec2(text_x, box.y + border + font * 1.25f), ImGui::GetColorU32(text_colour), hidden ? "Secret achievement." : a.text);
    dl->PopClipRect();
    dl->AddText(ImVec2(p.x + width - status_w - font * 0.5f, box.y + (icon + border * 2 - font) / 2),
                ImGui::GetColorU32(got ? ImVec4(0.47f, 0.86f, 0.47f, 1) : ImVec4(0.5f, 0.5f, 0.53f, 1)), status);
    ImGui::Dummy(ImVec2(width, height));
}

}  // namespace

void set_rom(const std::vector<uint8_t>* rom) { g_rom = rom; }
void set_texture_maker(std::function<unsigned(const uint8_t*, int, int)> make) { g_make_texture = std::move(make); }

void open_window()
{
    g_window = true;
    g_focus = true;
}

bool window_open() { return g_window; }

bool window_focused()
{
    const ImGuiWindow* w = ImGui::GetCurrentContext()->NavWindow;
    return g_window && w && w->RootWindow && std::string(w->RootWindow->Name) == kWindowName;
}

void close_window() { g_window = false; }

void draw_window()
{
    if (!g_window)
        return;
    if (!g_icons_made)
        make_icons();
    const ImGuiViewport* view = ImGui::GetMainViewport();
    const float font = ImGui::GetFontSize();
    if (g_focus) {
        ImGui::SetNextWindowFocus();
        g_focus = false;
    }
    ImGui::SetNextWindowPos(ImVec2(view->WorkPos.x + view->WorkSize.x * 0.5f, view->WorkPos.y + view->WorkSize.y * 0.5f),
                            ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(view->WorkSize.x * 0.96f, font * 34.0f), view->WorkSize.y * 0.86f), ImGuiCond_Appearing);
    if (ImGui::Begin(kWindowName, &g_window, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove)) {
        const int got = unlocked_count();
        ImGui::Text("%d / %d unlocked  (%d%%)", got, kCount, got * 100 / kCount);
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, ImVec4(0.35f, 0.67f, 0.35f, 1));
        ImGui::ProgressBar((float)got / kCount, ImVec2(-1, font * 0.7f), "");
        ImGui::PopStyleColor();
        ImGui::Separator();
        // The list scrolls; dragging it scrolls too (a touch screen).
        if (ImGui::BeginChild("list", ImVec2(0, 0), ImGuiChildFlags_NavFlattened)) {
            // Dragging scrolls it (a touch screen) and a flick carries on: the drag's speed,
            // smoothed over its last moments, is kept on release and eases away (friction), as
            // lists do on phones. A touch stops it.
            {
                static bool dragging = false;
                static float speed = 0.0f;              // pixels a second, down the list
                const ImGuiIO& io = ImGui::GetIO();
                const float dt = std::max(io.DeltaTime, 1.0f / 1000.0f);
                if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                    speed = 0.0f;
                if (ImGui::IsMouseDown(ImGuiMouseButton_Left) && (dragging
                        || (ImGui::IsWindowHovered() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f)))) {
                    dragging = true;
                    const float moved = -io.MouseDelta.y;
                    ImGui::SetScrollY(ImGui::GetScrollY() + moved);
                    const float blend = std::min(1.0f, dt * 20.0f);    // about the last 50 ms
                    speed += (moved / dt - speed) * blend;
                } else {
                    dragging = false;
                    if (std::fabs(speed) > font * 0.5f) {
                        const float y = ImGui::GetScrollY() + speed * dt;
                        if (y <= 0.0f || y >= ImGui::GetScrollMaxY())
                            speed = 0.0f;               // at an end: stop there
                        ImGui::SetScrollY(std::clamp(y, 0.0f, ImGui::GetScrollMaxY()));
                        speed *= std::exp(-dt * 2.5f);  // a quick flick runs on about a second
                    } else {
                        speed = 0.0f;
                    }
                }
            }
            // The rows aren't items a controller or a TV remote can move between, so up and
            // down (D-pad, left stick, arrow keys: a remote's D-pad) scroll it, and Page Up and
            // Page Down a page at a time. (Back, B or Esc closes it: menu_event.)
            if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {
                const bool down = ImGui::IsKeyDown(ImGuiKey_DownArrow) || ImGui::IsKeyDown(ImGuiKey_GamepadDpadDown)
                                  || ImGui::IsKeyDown(ImGuiKey_GamepadLStickDown);
                const bool up = ImGui::IsKeyDown(ImGuiKey_UpArrow) || ImGui::IsKeyDown(ImGuiKey_GamepadDpadUp)
                                || ImGui::IsKeyDown(ImGuiKey_GamepadLStickUp);
                float by = (float)(down - up) * font * 24.0f * ImGui::GetIO().DeltaTime;
                const float page = ImGui::GetWindowHeight() * 0.9f;
                if (ImGui::IsKeyPressed(ImGuiKey_PageDown))
                    by += page;
                if (ImGui::IsKeyPressed(ImGuiKey_PageUp))
                    by -= page;
                if (by != 0.0f)
                    ImGui::SetScrollY(std::clamp(ImGui::GetScrollY() + by, 0.0f, ImGui::GetScrollMaxY()));
            }
            const float width = ImGui::GetContentRegionAvail().x;
            for (int tier = Bronze; tier <= Platinum; tier++) {
                int n = 0, have = 0;
                for (int i = 0; i < kCount; i++)
                    if (kList[i].tier == tier)
                        n++, have += g_when[i] != 0;
                // The tier's heading: a band in its colour, its name and count.
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float h = font * 1.5f;
                dl->AddRectFilled(p, ImVec2(p.x + width, p.y + h), dim(kTierColour[tier], 0.22f));
                dl->AddCircleFilled(ImVec2(p.x + font * 0.7f, p.y + h / 2), font * 0.3f, ImGui::GetColorU32(kTierColour[tier]));
                char heading[48];
                std::snprintf(heading, sizeof(heading), "%s   %d / %d", kTierName[tier], have, n);
                dl->AddText(ImVec2(p.x + font * 1.3f, p.y + (h - font) / 2), ImGui::GetColorU32(kTierColour[tier]), heading);
                ImGui::Dummy(ImVec2(width, h));
                for (int i = 0; i < kCount; i++)
                    if (kList[i].tier == tier) {
                        ImGui::PushID(i);
                        row(i, width);
                        ImGui::PopID();
                    }
                ImGui::Dummy(ImVec2(width, font * 0.3f));
            }
        }
        ImGui::EndChild();
    }
    ImGui::End();
}

// The notice: one unlock at a time, sliding in from the right edge, held, then sliding out.
void draw_notice()
{
    static int showing = -1;
    static double start = 0;
    constexpr double kIn = 0.35, kHold = 3.5, kOut = 0.35;
    const double now = ImGui::GetTime();
    if (showing < 0 || now - start > kIn + kHold + kOut) {
        showing = take_new_unlock();
        start = now;
        if (showing < 0)
            return;
        g_sounds++;                                 // its chime, as it slides in
        if (!g_icons_made)
            make_icons();
    }
    const double t = now - start;
    float shown;                                    // 0: off the screen, 1: in place
    if (t < kIn)
        shown = (float)(t / kIn);
    else if (t < kIn + kHold)
        shown = 1.0f;
    else
        shown = 1.0f - (float)((t - kIn - kHold) / kOut);
    shown = std::clamp(shown, 0.0f, 1.0f);
    shown = 1.0f - (1.0f - shown) * (1.0f - shown) * (1.0f - shown);  // eases to a stop
    const Info& a = kList[showing];
    const ImGuiViewport* view = ImGui::GetMainViewport();
    const float font = ImGui::GetFontSize();
    const float icon = std::round(font * 2.2f), border = std::max(2.0f, std::round(font * 0.12f));
    char line[64];
    std::snprintf(line, sizeof(line), "%s achievement unlocked", kTierName[a.tier]);
    const float text_w = std::max(ImGui::CalcTextSize(line).x, ImGui::CalcTextSize(a.name).x);
    const float w = font * 1.6f + icon + border * 2 + text_w, h = icon + border * 2 + font * 0.8f;
    const float margin = font * 0.6f;
    // (left of the touch controls' menu button, when they're showing)
    const float right = std::min(view->WorkPos.x + view->WorkSize.x, touch_top_right_left());
    const float x = right - (w + margin) * shown + (view->WorkPos.x + view->WorkSize.x - right) * (1.0f - shown);
    const float y = view->WorkPos.y + font * 3.0f;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const ImVec4 tc = kTierColour[a.tier];
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), ImGui::GetColorU32(ImVec4(0.08f, 0.09f, 0.11f, 0.92f)), font * 0.3f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), ImGui::GetColorU32(ImVec4(tc.x, tc.y, tc.z, 0.9f)), font * 0.3f, 0, border);
    const ImVec2 box(x + font * 0.4f, y + font * 0.4f), box_end(box.x + icon + border * 2, box.y + icon + border * 2);
    dl->AddRectFilled(box, box_end, ImGui::GetColorU32(ImVec4(0.12f, 0.13f, 0.16f, 1.0f)));
    dl->AddRect(box, box_end, ImGui::GetColorU32(tc), 0.0f, 0, border);
    if (g_icons[showing].colour)
        dl->AddImage((ImTextureID)g_icons[showing].colour, ImVec2(box.x + border, box.y + border), ImVec2(box_end.x - border, box_end.y - border));
    const float tx = box_end.x + font * 0.6f;
    dl->AddText(ImVec2(tx, box.y + font * 0.1f), ImGui::GetColorU32(ImVec4(0.75f, 0.75f, 0.78f, 1)), line);
    dl->AddText(ImVec2(tx, box.y + font * 1.35f), ImGui::GetColorU32(ImVec4(1.0f, 0.86f, 0.47f, 1)), a.name);
}

}  // namespace achievements
