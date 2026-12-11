#include "time_attack.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <sstream>

#include "achievements.h"
#include "bus.h"
#include "save_slots.h"
#include "stages.h"
#include "state_io.h"

namespace time_attack {

bool g_keep_any = false;

namespace {

using namespace save_slots::screen;

// The game's RAM.
constexpr int kState = 0xF300, kHeld = 0xF308, kPressed = 0xF309;
constexpr int kStageIndex = 0xFF42;
constexpr int kPaused = 0xF41D;                     // bit 0: the game is paused
constexpr int kExitCountdown = 0xF340;              // word: a stage's end is playing out (exit reached)
constexpr int kBossDefeated = 0xF451;               // byte: the boss's death sequence has ended
constexpr int kMizrabelDown = 0xFF1F;               // byte: Mizrabel's last hit (boss_rush_results.asm)
constexpr int kContinues = 0xFF40;                  // continues + 1
// time_attack.asm's (RAM the game never uses).
constexpr int kActive = 0xFB00, kCells = 0xFB02;

enum Screen : uint8_t { Menu = 6, Best = 7, Results = 8 };
enum Mode : int { StageRun, RoundRun, FullRun };
constexpr int kRounds = 6;                          // stages.h's kLevels
constexpr int kMenuRows = 7;
enum MenuRow { RowMode, RowPick, RowDifficulty, RowRules, RowStart, RowWatch, RowBest };
constexpr int kFinishWait = 120;                    // frames from the last clear to the results
constexpr int kMaxFrames = 99 * 3600;               // (the clock stops at 99 minutes or so)

const char* const kRoundNames[kRounds] = {"ENCHANTED FOREST", "TOYLAND", "THE STORM", "THE LIBRARY", "THE CASTLE", "MIZRABEL"};

struct Pick {
    int mode = StageRun;
    int stage = 1;                                  // 1-28
    int round = 0;                                  // 0-5
    int difficulty = 0;                             // 0 Normal, 1 Hard
    bool vanilla = true;
    int first() const { return mode == StageRun ? stage : mode == RoundRun ? kLevels[round].first : 1; }
    int last() const { return mode == StageRun ? stage : mode == RoundRun ? kLevels[round].last : kStageCount; }
};

using Splits = std::array<int, kStageCount>;        // frames, by stage number - 1 (0: not played)

std::string key_of(const Pick& p)
{
    std::string key = p.mode == StageRun ? "stage-" + std::to_string(p.stage)
                    : p.mode == RoundRun ? "round-" + std::to_string(p.round + 1)
                                         : std::string("full");
    return key + (p.difficulty ? "-hard" : "-normal") + (p.vanilla ? "-vanilla" : "-enhanced");
}

struct Record {
    int total = 0;
    Splits splits{};
    int64_t when = 0;
};

std::string g_folder;
uint64_t g_cartridge = 0;
std::map<std::string, Record> g_records;
std::map<std::string, Splits> g_best_splits;        // each stage's best split, of any counted run
const char* g_notice = nullptr;
Pick g_pick;

enum class Phase { None, Starting, Playing, Finishing };
struct Run {
    Phase phase = Phase::None;
    Pick pick;
    int stage = 0;                                  // the stage being timed (0: none yet)
    bool over = false;                              // ... and it has been cleared
    bool armed = false;                             // its clear flag has been seen down (it can start up)
    Splits splits{};
    std::vector<int> order;                         // the stages played, in order
    int wait = 0;                                   // Finishing: frames left
    // An exit's flag is also a death's ($F340 counts down to the restart either way): the clear
    // counts once the next stage starts; the same stage starting again was a death, and the
    // frames since count after all.
    bool pending = false;
    int pending_frames = 0;
    bool cheats = false;                            // cheats were on at some point
    bool replay = false;                            // a replay plays it
};
Run g_run;
bool g_cheats_now = false;
bool g_rom_wanted = false;
bool g_abort = false;                               // a replay was stopped: to the menu
bool g_open = false;                                // Game > Time Attack: to the menu

struct ResultsShown {
    Pick pick;
    Splits splits{};
    std::vector<int> order;
    int total = 0, best_before = 0;                 // best_before 0: none
    bool new_record = false, counted = true, replay = false;
};
ResultsShown g_last;
bool g_have_last = false;

// The replay being recorded, or played.
struct Recording {
    bool on = false;
    std::vector<uint8_t> state;
    ReplaySettings settings;
    std::vector<rewind_log::FrameInput> inputs;
};
Recording g_rec;
bool g_record_request = false;
bool g_watch_request = false;
Recording g_play;                                   // the replay playing
size_t g_play_next = 0;
bool g_playing = false;
bool g_override_replay = false;                     // its settings are in use (from the request on)
bool g_replay_paused = false;                       // Start, while a replay plays
bool g_rewinding = false;                           // Rewind is stepping back: no tracking meanwhile

// A replay's tracking at the start of each game frame, so Rewind can put the clock back with
// the game (rewound). About as long as Rewind's longest history.
struct Mark {
    int frame = 0;
    Run run;
    size_t next = 0;
};
std::deque<Mark> g_marks;
constexpr size_t kMarks = 610 * 60;

int word(const Bus& bus, int a) { return bus.ram[a] << 8 | bus.ram[a + 1]; }
void set_word(Bus& bus, int a, int v)
{
    bus.ram[a] = (uint8_t)(v >> 8);
    bus.ram[a + 1] = (uint8_t)v;
}

// --- Times ---------------------------------------------------------------------

// Hundredths of a second, as Boss Rush's clock counts them (the frame rate is 59.92 Hz).
int hundredths(int frames)
{
    return (int)((int64_t)std::min(frames, kMaxFrames) * 27342 >> 14);
}

std::string format_time(int frames)
{
    const int cs = std::min(hundredths(frames), 99 * 6000 + 5999);
    char text[16];
    std::snprintf(text, sizeof(text), "%02d:%02d.%02d", cs / 6000, cs / 100 % 60, cs % 100);
    return text;
}

int total_of(const Splits& s)
{
    int n = 0;
    for (int v : s)
        n += v;
    return n;
}

// The HUD's eight cells (time_attack.asm's TaCells): the HUD's font, high priority, palette 0.
void put_cells(Bus& bus, int frames)
{
    const std::string text = format_time(frames);
    for (int i = 0; i < 8; i++) {
        const char c = text[i];
        const int tile = c == ':' ? 0x3B : c == '.' ? 0x36 : 0x10 + (c - '0');
        set_word(bus, kCells + 2 * i, 0x8000 | tile);
    }
}

// --- Records and replays -------------------------------------------------------

std::filesystem::path records_path()
{
    return std::filesystem::u8path(g_folder + "records.dat");
}

std::filesystem::path replay_path(const std::string& key)
{
    return std::filesystem::u8path(g_folder + "replays/" + key + ".replay");
}

// records.dat, a text file: "run KEY TOTAL WHEN S1 ... S28" for each best run, and
// "splits KEY S1 ... S28" for each stage's best split.
void read_records()
{
    g_records.clear();
    g_best_splits.clear();
    if (g_folder.empty())
        return;
    std::ifstream file(records_path());
    std::string line;
    while (std::getline(file, line)) {
        std::istringstream in(line);
        std::string kind, key;
        in >> kind >> key;
        if (kind == "run") {
            Record r;
            in >> r.total >> r.when;
            for (int& v : r.splits)
                in >> v;
            if (in && r.total > 0)
                g_records[key] = r;
        } else if (kind == "splits") {
            Splits s{};
            for (int& v : s)
                in >> v;
            if (in)
                g_best_splits[key] = s;
        }
    }
}

bool write_text_file(const std::filesystem::path& path, const std::string& text)
{
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path temp = path;
    temp += ".new";                                 // (a crash mid-write leaves the old file)
    {
        std::ofstream f(temp, std::ios::binary | std::ios::trunc);
        f.write(text.data(), (std::streamsize)text.size());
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

bool write_records()
{
    if (g_folder.empty())
        return false;
    std::string text = "# Castle of Illusion port: Time Attack's best times (game frames)\n";
    for (const auto& [key, r] : g_records) {
        text += "run " + key + " " + std::to_string(r.total) + " " + std::to_string(r.when);
        for (int v : r.splits)
            text += " " + std::to_string(v);
        text += "\n";
    }
    for (const auto& [key, s] : g_best_splits) {
        text += "splits " + key;
        for (int v : s)
            text += " " + std::to_string(v);
        text += "\n";
    }
    return write_text_file(records_path(), text);
}

// A replay file: "COIRPLAY", the format's version, the cartridge's hash, the run (mode, stage,
// round, difficulty, rules), the settings it was played with, then the machine as the run
// began (a save state, packed as Rewind packs its own) and each frame's input from then on.
constexpr char kReplayMagic[8] = {'C', 'O', 'I', 'R', 'P', 'L', 'A', 'Y'};
constexpr uint32_t kReplayVersion = 1;

bool write_replay(const std::string& key, const Pick& pick, const Recording& rec)
{
    if (g_folder.empty())
        return false;
    StateWriter w;
    w.bytes(kReplayMagic, sizeof(kReplayMagic));
    w.put(kReplayVersion);
    w.put(g_cartridge);
    w.put<int32_t>(pick.mode);
    w.put<int32_t>(pick.stage);
    w.put<int32_t>(pick.round);
    w.put<int32_t>(pick.difficulty);
    w.put(pick.vanilla);
    w.put(rec.settings.widescreen);
    w.put(rec.settings.smooth_swing);
    w.put(rec.settings.easy_bounce);
    w.put(rec.settings.mdplus);
    std::vector<uint8_t> packed;
    rewind_log::pack(rec.state, packed);
    w.put<uint32_t>((uint32_t)packed.size());
    w.bytes(packed.data(), packed.size());
    std::vector<uint8_t> inputs;
    for (const rewind_log::FrameInput& in : rec.inputs) {
        inputs.push_back(in.p1);
        inputs.insert(inputs.end(), std::begin(in.coop), std::end(in.coop));
        inputs.push_back((uint8_t)in.jump_stage);
        inputs.push_back(in.airborne);
    }
    rewind_log::pack(inputs, packed);
    w.put<uint32_t>((uint32_t)rec.inputs.size());
    w.put<uint32_t>((uint32_t)packed.size());
    w.bytes(packed.data(), packed.size());
    std::string text(w.data.begin(), w.data.end());
    return write_text_file(replay_path(key), text);
}

constexpr size_t kInputBytes = 12;                  // a FrameInput in a replay file

bool read_replay(const std::string& key, Pick& pick, Recording& rec)
{
    if (g_folder.empty())
        return false;
    std::ifstream file(replay_path(key), std::ios::binary);
    if (!file)
        return false;
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    StateReader r(data.data(), data.size());
    char magic[8];
    r.bytes(magic, sizeof(magic));
    if (!r.ok() || std::memcmp(magic, kReplayMagic, sizeof(magic)) != 0 || r.get<uint32_t>() != kReplayVersion
        || r.get<uint64_t>() != g_cartridge)
        return false;
    pick.mode = r.get<int32_t>();
    pick.stage = r.get<int32_t>();
    pick.round = r.get<int32_t>();
    pick.difficulty = r.get<int32_t>();
    pick.vanilla = r.get<bool>();
    rec.settings.widescreen = r.get<bool>();
    rec.settings.smooth_swing = r.get<bool>();
    rec.settings.easy_bounce = r.get<bool>();
    rec.settings.mdplus = r.get<bool>();
    std::vector<uint8_t> packed(r.get<uint32_t>());
    if (packed.size() > r.left())
        return false;
    r.bytes(packed.data(), packed.size());
    if (!rewind_log::unpack(packed, rec.state))
        return false;
    const uint32_t frames = r.get<uint32_t>();
    packed.resize(r.get<uint32_t>());
    if (!r.ok() || packed.size() > r.left())
        return false;
    r.bytes(packed.data(), packed.size());
    std::vector<uint8_t> inputs;
    if (!r.ok() || !rewind_log::unpack(packed, inputs) || inputs.size() != (size_t)frames * kInputBytes)
        return false;
    rec.inputs.resize(frames);
    for (uint32_t i = 0; i < frames; i++) {
        const uint8_t* p = &inputs[i * kInputBytes];
        rewind_log::FrameInput& in = rec.inputs[i];
        in.p1 = p[0];
        std::memcpy(in.coop, p + 1, sizeof(in.coop));
        in.jump_stage = (int8_t)p[10];
        in.airborne = p[11];
    }
    return pick.mode >= StageRun && pick.mode <= FullRun && pick.stage >= 1 && pick.stage <= kStageCount
           && pick.round >= 0 && pick.round < kRounds && (pick.difficulty == 0 || pick.difficulty == 1);
}

bool replay_exists(const Pick& p)
{
    std::error_code ec;
    return !g_folder.empty() && std::filesystem::exists(replay_path(key_of(p)), ec);
}

// --- The screens -----------------------------------------------------------------

constexpr int kLabelColumn = 7, kValueColumn = 20;     // (20: "ENCHANTED FOREST" and its > fit inside the frame)

int menu_middle(int row) { return 40 + 24 * row; }

bool choosable(int row)
{
    if (row == RowPick)
        return g_pick.mode != FullRun;
    if (row == RowWatch)
        return replay_exists(g_pick);
    return true;
}

const char* mode_name(int mode)
{
    return mode == StageRun ? "STAGE" : mode == RoundRun ? "ROUND" : "FULL GAME";
}

std::string pick_name(const Pick& p)
{
    return p.mode == StageRun ? "STAGE " + std::to_string(p.stage) : p.mode == RoundRun ? kRoundNames[p.round] : "FULL GAME";
}

std::string rules_line(const Pick& p)
{
    return std::string(p.difficulty ? "HARD" : "NORMAL") + " - " + (p.vanilla ? "VANILLA" : "ENHANCED");
}

// The menu's warning that cheats are on, as last drawn (run_menu redraws when that changes).
bool g_cheats_warning = false;

bool cheats_warning() { return g_cheats_now && !g_keep_any; }

void draw_menu(Bus& bus)
{
    g_cheats_warning = cheats_warning();
    clear(bus);
    box(bus, 0, 28);
    put_centred(bus, 12, "TIME ATTACK");
    auto line = [&](int row, const std::string& label, const std::string& value) {
        const int y = menu_middle(row) - 4, attributes = choosable(row) ? 0 : kGrey;
        put(bus, y, kLabelColumn, label, attributes);
        if (!value.empty())
            put(bus, y, kValueColumn, value, attributes);
        if (row <= RowRules && choosable(row)) {    // < and >: left and right change it
            put(bus, y, kValueColumn - 2, "<", attributes);
            put(bus, y, kValueColumn + (int)value.size() + 1, ">", attributes);
        }
    };
    line(RowMode, "RUN", mode_name(g_pick.mode));
    line(RowPick, g_pick.mode == RoundRun ? "ROUND" : "STAGE",
         g_pick.mode == StageRun ? std::to_string(g_pick.stage) : g_pick.mode == RoundRun ? kRoundNames[g_pick.round] : "1-28");
    line(RowDifficulty, "DIFFICULTY", g_pick.difficulty ? "HARD" : "NORMAL");
    line(RowRules, "RULES", g_pick.vanilla ? "VANILLA" : "ENHANCED");
    const auto best = g_records.find(key_of(g_pick));
    line(RowStart, "START", "BEST " + (best == g_records.end() ? std::string("--:--.--") : format_time(best->second.total)));
    line(RowWatch, "WATCH BEST RUN", "");
    line(RowBest, "BEST TIMES", "");
    if (g_cheats_warning)                           // (a run with a cheat on isn't recorded: finish)
        put_centred(bus, 204, "CHEATS ON - TIMES NOT SAVED");
    drawn(bus);
}

void draw_best(Bus& bus)
{
    clear(bus);
    box(bus, 0, 28);
    put_centred(bus, 12, "BEST TIMES");
    put_centred(bus, 28, std::string(g_pick.mode == StageRun ? "STAGES" : g_pick.mode == RoundRun ? "ROUNDS" : "FULL GAME")
                             + " - " + rules_line(g_pick));
    Pick p = g_pick;
    auto best = [&](const Pick& q) {
        const auto r = g_records.find(key_of(q));
        return r == g_records.end() ? std::string("--:--.--") : format_time(r->second.total);
    };
    if (p.mode == StageRun) {
        for (int i = 0; i < kStageCount; i++) {
            p.stage = i + 1;
            char number[4];
            std::snprintf(number, sizeof(number), "%02d", i + 1);
            put(bus, 48 + 12 * (i % 14), i < 14 ? 7 : 23, std::string(number) + " " + best(p));
        }
    } else if (p.mode == RoundRun) {
        for (int i = 0; i < kRounds; i++) {
            p.round = i;
            put(bus, 52 + 20 * i, 7, kRoundNames[i]);
            put(bus, 52 + 20 * i, 27, best(p));
        }
    } else {
        const auto r = g_records.find(key_of(p));
        put(bus, 52, 7, "TOTAL");
        put(bus, 52, 27, best(p));
        for (int i = 0; i < kRounds; i++) {
            int frames = 0;
            if (r != g_records.end())
                for (int s = kLevels[i].first; s <= kLevels[i].last; s++)
                    frames += r->second.splits[s - 1];
            put(bus, 76 + 16 * i, 7, kRoundNames[i]);
            put(bus, 76 + 16 * i, 27, r == g_records.end() ? std::string("--:--.--") : format_time(frames));
        }
    }
    drawn(bus);
}

void draw_results(Bus& bus)
{
    const ResultsShown& r = g_last;
    clear(bus);
    box(bus, 0, 28);
    put_centred(bus, 12, pick_name(r.pick) + (r.replay ? " - REPLAY" : ""));
    put_centred(bus, 28, rules_line(r.pick));
    int y = 44;
    std::vector<std::pair<std::string, int>> lines;
    if (r.pick.mode == FullRun) {
        for (int i = 0; i < kRounds; i++) {
            int frames = 0;
            for (int s = kLevels[i].first; s <= kLevels[i].last; s++)
                frames += r.splits[s - 1];
            lines.push_back({kRoundNames[i], frames});
        }
    } else {
        for (int s : r.order)
            lines.push_back({"STAGE " + std::to_string(s), r.splits[s - 1]});
    }
    if (lines.size() > 6) {                         // (The Library's ten stages: two columns)
        const int rows = ((int)lines.size() + 1) / 2;
        for (int i = 0; i < (int)lines.size(); i++) {
            char number[4];
            std::snprintf(number, sizeof(number), "%02d", r.order[i]);
            put(bus, y + 12 * (i % rows), i < rows ? 7 : 23, std::string(number) + " " + format_time(lines[i].second));
        }
        y += 12 * rows;
    } else if (lines.size() > 1) {
        for (const auto& [name, frames] : lines) {
            put(bus, y, 7, name);
            put(bus, y, 27, format_time(frames));
            y += 16;
        }
    }
    y += 4;
    put(bus, y, 7, "TOTAL");
    put(bus, y, 27, format_time(r.total));
    y += 16;
    if (r.best_before > 0 && !r.replay) {           // (a replay: its times only)
        put(bus, y, 7, r.new_record ? "OLD BEST" : "BEST");
        put(bus, y, 27, format_time(r.best_before));
        y += 16;
        const int gap = std::abs(r.total - r.best_before);
        if (gap > 0) {
            put(bus, y, 7, r.total < r.best_before ? "FASTER BY" : "SLOWER BY");
            put(bus, y, 27, format_time(gap));
        } else {
            put(bus, y, 7, "THE SAME TIME");
        }
        y += 16;
    }
    if (r.replay)
        ;
    else if (!r.counted)
        put_centred(bus, std::max(y, 184), "NOT RECORDED - CHEATS ON");
    else if (r.new_record)
        put_centred(bus, std::max(y, 184), "NEW RECORD");
    put_centred(bus, 204, "PRESS START TO CONTINUE");
    drawn(bus);
}

void draw(Bus& bus)
{
    switch (bus.ram[kScreen]) {
    case Menu: draw_menu(bus); break;
    case Best: draw_best(bus); break;
    case Results: draw_results(bus); break;
    default: break;
    }
}

void show(Bus& bus, Screen screen, int row)
{
    bus.ram[kScreen] = screen;
    draw(bus);
    swing_to(bus, row, cursor_y(screen, row));
}

// From anywhere in the game (level play, a game over...) to one of the screens: RAM cleared as
// the game itself does before its title (DemoPlayback), then the screen's set-up (GameState $08).
void leave_to(Bus& bus, Screen screen, int row)
{
    std::fill(bus.ram, bus.ram + 0xFB00, (uint8_t)0);
    std::fill(bus.ram + 0xFF50, bus.ram + 0xFF60, (uint8_t)0);
    set_word(bus, kStageIndex, 0);                  // (as DemoPlayback does: a new game starts at stage 1)
    bus.ram[kActive] = 0;
    bus.ram[kScreen] = screen;
    bus.ram[kRow] = (uint8_t)row;
    set_word(bus, kCursorY, cursor_y(screen, row));
    draw(bus);
    set_word(bus, kState, 0x08);
}

// --- Runs --------------------------------------------------------------------------

void start_run(Bus& bus, const Pick& pick, bool replay)
{
    g_run = Run{};
    g_run.phase = Phase::Starting;
    g_run.pick = pick;
    g_run.replay = replay;
    g_run.cheats = g_cheats_now;
    // A new game at the first stage, as the options screen would start it: no Boss Rush, no
    // Hardcore, no save slot (Bus::start_game_at_stage clears the slot's game and the screens).
    bus.ram[0xFF0F] = (uint8_t)pick.difficulty;
    bus.ram[0xFF10] = bus.ram[0xFF1E] = 0;
    bus.ram[0xFF28] = bus.ram[0xFF29] = 0;
    bus.ram[kMizrabelDown] = 0;
    bus.jump_stage = ::kStageIndex[pick.first() - 1];
    if (!replay) {
        g_rec = Recording{};
        g_record_request = true;
    }
}

bool boss_stage(int stage)
{
    return stage == 5 || stage == 9 || stage == 13 || stage == 23 || stage == 27;
}

bool cleared(const Bus& bus, int stage)
{
    if (stage == kStageCount)
        return bus.ram[kMizrabelDown] != 0;
    if (boss_stage(stage))
        return bus.ram[kBossDefeated] != 0;
    return word(bus, kExitCountdown) != 0;
}

void stop_recording()
{
    g_rec.on = false;
    g_record_request = false;
}

void abort_run(Bus& bus, bool to_menu)
{
    if (g_run.phase != Phase::None)
        std::printf("Time Attack: %s stopped\n", pick_name(g_run.pick).c_str());
    g_run = Run{};
    stop_recording();
    g_playing = false;
    g_override_replay = false;
    bus.ram[kActive] = 0;
    if (to_menu)
        leave_to(bus, Menu, RowStart);
}

void finish(Bus& bus)
{
    ResultsShown r;
    r.pick = g_run.pick;
    r.splits = g_run.splits;
    r.order = g_run.order;
    r.total = total_of(r.splits);
    r.replay = g_run.replay;
    r.counted = !g_run.cheats || g_keep_any;
    const std::string key = key_of(r.pick);
    const auto best = g_records.find(key);
    r.best_before = best == g_records.end() ? 0 : best->second.total;
    if (!r.replay && !g_run.cheats && r.pick.mode == FullRun)
        achievements::time_attack_full_run();
    if (!r.replay && r.counted) {
        Splits& each = g_best_splits[key];
        for (int s : r.order)
            if (r.splits[s - 1] > 0 && (each[s - 1] == 0 || r.splits[s - 1] < each[s - 1]))
                each[s - 1] = r.splits[s - 1];
        if (r.best_before == 0 || r.total < r.best_before) {
            r.new_record = true;
            g_records[key] = {r.total, r.splits, (int64_t)std::time(nullptr)};
            if (g_rec.on && !write_replay(key, r.pick, g_rec)) {
                g_notice = "Could not save the replay";
                std::fprintf(stderr, "Could not write %s\n", replay_path(key).u8string().c_str());
            }
        }
        if (!write_records()) {
            g_notice = "Could not save the Time Attack records";
            if (!g_folder.empty())
                std::fprintf(stderr, "Could not write %s\n", records_path().u8string().c_str());
        }
    }
    std::printf("Time Attack: %s %s%s, %s (%d frames)%s%s\n", key.c_str(), r.replay ? "replay " : "", "finished",
                format_time(r.total).c_str(), r.total, r.new_record ? ", new record" : "", r.counted ? "" : ", not recorded (cheats)");
    for (int s : r.order)
        std::printf("  stage %d %s (%d frames)\n", s, format_time(r.splits[s - 1]).c_str(), r.splits[s - 1]);
    g_last = r;
    g_have_last = true;
    const bool replay = g_run.replay;
    g_run = Run{};
    stop_recording();
    if (!replay)
        g_override_replay = false;                  // (a replay's settings stay until its last input)
    bus.ram[kActive] = 0;
    leave_to(bus, Results, 0);
}

// The run, at the top of each main loop.
void track(Bus& bus)
{
    const int state = word(bus, kState);
    static const bool trace = std::getenv("COI_TA_TRACE") != nullptr;
    if (trace)
        std::printf("ta: state %02X stage %d exit %04X boss %02X miz %02X paused %d phase %d\n", state,
                    stage_number(word(bus, kStageIndex)), word(bus, kExitCountdown), bus.ram[kBossDefeated], bus.ram[kMizrabelDown],
                    bus.ram[kPaused] & 1, (int)g_run.phase);
    const bool title = state <= 0x06 || ((state == 0x08 || state == 0x0A) && bus.ram[kScreen] <= 5);
    if (title) {                                    // a game over (or a reset): back to the menu
        abort_run(bus, true);
        return;
    }
    if (state == 0x0C && g_run.phase == Phase::Starting) {
        g_run.phase = Phase::Playing;
        bus.ram[kContinues] = 1;                    // no continues: a game over ends the run
    }
    if (g_run.phase == Phase::Starting)
        return;
    if (g_run.pending && (state == 0x0C || state == 0x0E)) {
        const int stage = stage_number(word(bus, kStageIndex));
        if (stage != 0 && stage != g_run.stage) {   // the exit: on to the next stage
            g_run.pending = false;
            if (g_run.stage == g_run.pick.last()) {
                finish(bus);
                return;
            }
        } else if (state == 0x0C) {                 // the same stage again: a death
            g_run.pending = false;
            g_run.over = false;
            int& split = g_run.splits[g_run.stage - 1];
            split = std::min(split + g_run.pending_frames, kMaxFrames);
        }
    }
    if (state == 0x0C)
        g_run.armed = false;                        // (a clear flag may still be up at a level start)
    // A new stage: at a level start, or straight from the one before in level play (the acts of
    // a level follow on without one). The stage before it is over.
    if ((state == 0x0C || state == 0x0E) && g_run.phase == Phase::Playing && !g_run.pending) {
        const int stage = stage_number(word(bus, kStageIndex));
        if (stage != 0 && stage != g_run.stage) {
            g_run.stage = stage;
            g_run.over = false;
            g_run.armed = false;
            g_run.order.push_back(stage);
            bus.ram[kMizrabelDown] = 0;
        }
    }
    if (state == 0x0E && g_run.pending && !(bus.ram[kPaused] & 1))
        g_run.pending_frames++;
    if (state == 0x0E && g_run.stage && !g_run.over && g_run.phase == Phase::Playing) {
        const bool flag = cleared(bus, g_run.stage);
        if (!flag)
            g_run.armed = true;
        if (flag && g_run.armed && !boss_stage(g_run.stage) && g_run.stage != kStageCount) {
            g_run.over = true;                      // (an exit, or a death: pending)
            g_run.pending = true;
            g_run.pending_frames = 0;
        } else if (flag && g_run.armed) {
            g_run.over = true;
            if (g_run.stage == g_run.pick.last()) {
                g_run.phase = Phase::Finishing;
                g_run.wait = kFinishWait;
            }
        } else if (!(bus.ram[kPaused] & 1)) {
            int& split = g_run.splits[g_run.stage - 1];
            split = std::min(split + 1, kMaxFrames);
        }
    }
    // Paused: A starts the run again, B leaves it for the menu (not in a replay).
    if (state == 0x0E && (bus.ram[kPaused] & 1) && !g_run.replay) {
        if (bus.ram[kPressed] & BTN_A) {
            const Pick pick = g_run.pick;
            std::printf("Time Attack: %s started again\n", pick_name(pick).c_str());
            start_run(bus, pick, false);
            return;
        }
        if (bus.ram[kPressed] & BTN_B) {
            abort_run(bus, true);
            return;
        }
    }
    bus.ram[kActive] = 1;
    put_cells(bus, total_of(g_run.splits));
    // The results: kFinishWait frames after the last clear, or as soon as level play ends (the
    // next stage's start, the ending; a stage's end may not come back to the main loop for a while).
    if (g_run.phase == Phase::Finishing && (--g_run.wait <= 0 || state != 0x0E))
        finish(bus);
}

// --- The screens' buttons ------------------------------------------------------

void change(Bus& bus, int row, int by)
{
    switch (row) {
    case RowMode: g_pick.mode = (g_pick.mode + by + 3) % 3; break;
    case RowPick:
        if (g_pick.mode == StageRun)
            g_pick.stage = (g_pick.stage - 1 + by + kStageCount) % kStageCount + 1;
        else
            g_pick.round = (g_pick.round + by + kRounds) % kRounds;
        break;
    case RowDifficulty: g_pick.difficulty ^= 1; break;
    case RowRules: g_pick.vanilla = !g_pick.vanilla; break;
    default: return;
    }
    draw_menu(bus);
}

void run_menu(Bus& bus)
{
    if (cheats_warning() != g_cheats_warning)      // a cheat switched on or off in the F1 menu
        draw_menu(bus);
    const int row = bus.ram[kRow] % kMenuRows;
    const uint8_t pressed = bus.ram[kPressed], held = bus.ram[kHeld];
    if (pressed & BTN_B) {
        back_to_first(bus, 3);
        return;
    }
    if (row <= RowRules && (pressed & (BTN_LEFT | BTN_RIGHT))) {
        change(bus, row, pressed & BTN_LEFT ? -1 : 1);
        return;
    }
    if (pressed & (BTN_C | BTN_START | BTN_A)) {
        if (!choosable(row))
            return;
        switch (row) {
        case RowStart:
            std::printf("Time Attack: %s, %s\n", key_of(g_pick).c_str(), "started");
            start_run(bus, g_pick, false);
            break;
        case RowWatch:
            g_watch_request = true;
            break;
        case RowBest:
            show(bus, Best, RowBest);
            break;
        default:
            change(bus, row, 1);
            break;
        }
        return;
    }
    const uint8_t direction = (bus.ram[kMickey + 3] == 4 ? pressed : held | pressed) & (BTN_UP | BTN_DOWN);
    if (direction == BTN_UP || direction == BTN_DOWN) {
        int to = row;
        do
            to = (to + (direction == BTN_UP ? kMenuRows - 1 : 1)) % kMenuRows;
        while (to != row && !choosable(to));
        if (to != row)
            swing_to(bus, to, cursor_y(Menu, to));
    }
}

void run_screen(Bus& bus)
{
    const int screen = bus.ram[kScreen];
    if (screen == Menu) {
        run_menu(bus);
        return;
    }
    if (screen == Results)                          // no Mickey here (leave_to brings him back)
        std::fill(bus.ram + kMickey, bus.ram + kMickey + 0x40 * (kSwingLinks + 1), (uint8_t)0);
    if (!(bus.ram[kPressed] & (BTN_B | BTN_C | BTN_START | BTN_A)))
        return;
    if (screen == Results)
        leave_to(bus, Menu, RowStart);
    else
        show(bus, Menu, RowBest);
}

}  // namespace

void init(const std::string& folder, uint64_t cartridge)
{
    g_folder = folder;
    g_cartridge = cartridge;
    read_records();
}

int cursor_y(int screen, int row)
{
    if (screen == Menu)
        return menu_middle(row) + 24;
    return menu_middle(RowBest) + 24;               // Best Times: where BEST TIMES was
}

bool g_quick_vanilla = true;                        // (set_quick_vanilla)

void open_menu(Bus& bus)
{
    g_pick.vanilla = g_quick_vanilla;               // RULES as the Quick Settings in use
    read_records();
    show(bus, Menu, RowStart);
}

void set_quick_vanilla(bool vanilla)
{
    g_quick_vanilla = vanilla;
}

void open_from_menu()
{
    g_pick.vanilla = g_quick_vanilla;
    g_open = true;
    g_playing = false;
}

void main_loop(Bus& bus)
{
    if (g_rewinding)
        return;                                     // (rewound puts the tracking back)
    if (g_open) {
        g_open = false;
        g_abort = false;
        read_records();
        abort_run(bus, true);
    }
    if (g_abort) {
        g_abort = false;
        abort_run(bus, true);
    }
    if (g_run.phase != Phase::None)
        track(bus);
    const int state = word(bus, kState);
    if (g_run.phase == Phase::None && state == 0x0A && bus.ram[kScreen] > 5)
        run_screen(bus);
    g_rom_wanted = g_run.phase != Phase::None || g_playing || g_override_replay || bus.ram[kScreen] > 5;
}

void reset()
{
    g_run = Run{};
    stop_recording();
    g_playing = false;
    g_watch_request = false;
    g_override_replay = false;
    g_abort = false;
    g_rom_wanted = false;
    g_replay_paused = false;
    g_rewinding = false;
    g_marks.clear();
}

bool active()
{
    return g_run.phase != Phase::None || g_playing;
}

bool rom_wanted()
{
    return g_rom_wanted;
}

Override override_now()
{
    Override o;
    if (g_override_replay || g_playing) {
        o.on = true;
        o.widescreen = g_play.settings.widescreen;
        o.smooth_swing = g_play.settings.smooth_swing;
        o.easy_bounce = g_play.settings.easy_bounce;
        o.vanilla_look = g_pick.vanilla;            // (the replay's run, take_watch_request)
        return o;
    }
    if (g_run.phase == Phase::None)
        return o;
    o.on = true;
    o.vanilla_look = g_run.pick.vanilla;
    if (g_run.pick.vanilla)
        return o;                                   // all off
    if (g_rec.on) {                                 // Enhanced: as the run began, for its replay
        o.widescreen = g_rec.settings.widescreen;
        o.smooth_swing = g_rec.settings.smooth_swing;
        o.easy_bounce = g_rec.settings.easy_bounce;
    } else {
        o.on = false;                               // (until the recording starts: the player's)
    }
    return o;
}

void set_cheats(bool on)
{
    g_cheats_now = on;
    if (on && g_run.phase != Phase::None && !g_run.replay)
        g_run.cheats = true;
}

bool take_record_request()
{
    const bool due = g_record_request;
    g_record_request = false;
    return due;
}

void begin_recording(std::vector<uint8_t>&& state, const ReplaySettings& settings)
{
    g_rec = Recording{};
    g_rec.on = true;
    g_rec.state = std::move(state);
    g_rec.settings = settings;
}

void record_input(const rewind_log::FrameInput& input)
{
    if (g_rec.on && g_run.phase != Phase::None && g_rec.inputs.size() < (size_t)kMaxFrames * 2)
        g_rec.inputs.push_back(input);
}

bool take_watch_request(Replay& replay)
{
    if (!g_watch_request)
        return false;
    g_watch_request = false;
    Pick pick;
    g_play = Recording{};
    if (!read_replay(key_of(g_pick), pick, g_play)) {
        g_notice = "This replay can't be played";
        g_override_replay = false;
        return false;
    }
    g_play_next = 0;
    g_pick = pick;
    g_override_replay = true;
    replay.state = g_play.state;
    replay.settings = g_play.settings;
    return true;
}

void begin_replay()
{
    // The machine is now as the run began: its first main loop starts it (the stage jump is in
    // the state), so the run is set as start_run left it.
    g_run = Run{};
    g_run.phase = Phase::Starting;
    g_run.pick = g_pick;
    g_run.replay = true;
    g_playing = true;
    g_override_replay = true;
    g_replay_paused = false;
    g_marks.clear();
    std::printf("Time Attack: replay of %s, %zu frames\n", key_of(g_pick).c_str(), g_play.inputs.size());
}

const rewind_log::FrameInput* replay_input()
{
    if (!g_playing)
        return nullptr;
    if (g_play_next >= g_play.inputs.size()) {
        g_playing = false;                          // its last input has run (the results are showing)
        g_override_replay = false;
        if (g_run.phase != Phase::None)             // (it didn't reach its end as recorded)
            g_abort = true;
        return nullptr;
    }
    return &g_play.inputs[g_play_next++];
}

void stop_replay()
{
    if (!g_playing)
        return;
    g_replay_paused = false;
    g_playing = false;
    g_override_replay = false;
    g_abort = true;
}

bool replaying()
{
    return g_playing;
}

void pause_replay()
{
    if (!g_playing)
        return;
    g_replay_paused = !g_replay_paused;
    g_notice = g_replay_paused ? "Replay paused" : "Replay playing";
}

bool replay_paused()
{
    return g_playing && g_replay_paused;
}

void frame_start(int frame)
{
    if (!g_playing || g_rewinding)
        return;
    while (!g_marks.empty() && g_marks.back().frame >= frame)
        g_marks.pop_back();
    g_marks.push_back({frame, g_run, g_play_next});
    if (g_marks.size() > kMarks)
        g_marks.pop_front();
}

void set_rewinding(bool on)
{
    g_rewinding = on;
}

void rewound(int frame)
{
    g_rewinding = false;
    while (!g_marks.empty() && g_marks.back().frame > frame)
        g_marks.pop_back();
    if (g_marks.empty() || g_marks.back().frame != frame)
        return;
    g_run = g_marks.back().run;
    g_play_next = g_marks.back().next;
    g_marks.pop_back();                             // (frame_start marks it again)
}

void replay_failed(const char* why)
{
    g_notice = why;
    g_override_replay = false;
    g_playing = false;
    std::printf("Time Attack: %s\n", why);
}

bool start_from_command_line(const std::string& spec)
{
    std::vector<std::string> parts;
    std::stringstream in(spec);
    for (std::string part; std::getline(in, part, ':');)
        parts.push_back(part);
    if (parts.empty())
        return false;
    Pick p;
    size_t next = 1;
    if (parts[0] == "stage" && parts.size() > 1) {
        p.mode = StageRun;
        p.stage = std::atoi(parts[1].c_str());
        next = 2;
    } else if (parts[0] == "round" && parts.size() > 1) {
        p.mode = RoundRun;
        p.round = std::atoi(parts[1].c_str()) - 1;
        next = 2;
    } else if (parts[0] == "full") {
        p.mode = FullRun;
    } else {
        return false;
    }
    for (; next < parts.size(); next++) {
        const std::string& w = parts[next];
        if (w == "normal") p.difficulty = 0;
        else if (w == "hard") p.difficulty = 1;
        else if (w == "vanilla") p.vanilla = true;
        else if (w == "enhanced") p.vanilla = false;
        else return false;
    }
    if (p.stage < 1 || p.stage > kStageCount || p.round < 0 || p.round >= kRounds)
        return false;
    g_pick = p;
    return true;
}

void start_now(Bus& bus)
{
    start_run(bus, g_pick, false);
}

void watch_now()
{
    g_watch_request = true;
}

std::string last_results()
{
    if (!g_have_last)
        return "";
    std::string line = key_of(g_last.pick) + " " + format_time(g_last.total) + " (" + std::to_string(g_last.total) + " frames)";
    for (int s : g_last.order)
        line += " " + std::to_string(s) + ":" + std::to_string(g_last.splits[s - 1]);
    return line;
}

const char* notice()
{
    const char* n = g_notice;
    g_notice = nullptr;
    return n;
}

}  // namespace time_attack
