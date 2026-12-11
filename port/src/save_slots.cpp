#include "save_slots.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

#include "bus.h"
#include "stages.h"
#include "state_io.h"
#include "time_attack.h"

namespace save_slots {

bool g_on = false;
bool g_quiet = false;

namespace {

// The machine's RAM used here (save_slots.asm has what its own code reads).
constexpr int kGameSlot = 0xFF2B;                   // the slot the game being played saves in, 1-3
constexpr int kGameId = 0xFF2C;                     // long: the game's id
constexpr int kScreen = 0xFF50;                     // byte: Screen
constexpr int kToTitle = 0xFF51;                    // byte: on the way back to the title
constexpr int kChosenSlot = 0xFF52;                 // byte: the new game's slot (1-3; 0: No Save)
constexpr int kDirty = 0xFF53, kCursorY = 0xFF54;
constexpr int kScratch = 0xFF50, kScratchEnd = 0xFF60;
constexpr int kMap = 0x8000;                        // 28 rows of 40 words for plane A, then plane B
// The game's.
constexpr int kState = 0xF300, kHeld = 0xF308, kPressed = 0xF309, kRow = 0xF41E;
constexpr int kCameraB = 0xFAC0;                    // word: plane B's vertical scroll (VInt sends it)
constexpr int kMickey = 0xD400;                     // the cursor's object

enum Screen : uint8_t { None, First, NewSlots, LoadSlots, Sure, Options };   // (6 on: Time Attack's)
constexpr int kFirstRows = 4;                      // New Game, Load Game, No Save, Time Attack

int word(const Bus& bus, int a) { return bus.ram[a] << 8 | bus.ram[a + 1]; }
void set_word(Bus& bus, int a, int v)
{
    bus.ram[a] = (uint8_t)(v >> 8);
    bus.ram[a + 1] = (uint8_t)v;
}
uint32_t long_at(const Bus& bus, int a) { return (uint32_t)word(bus, a) << 16 | (uint32_t)word(bus, a + 2); }
void set_long(Bus& bus, int a, uint32_t v)
{
    set_word(bus, a, (int)(v >> 16));
    set_word(bus, a + 2, (int)(v & 0xFFFF));
}

// The progress saved, as the game's RAM has it when a level start (GameState $0C) begins,
// before that resets anything: what the game carries from stage to stage.
struct Field {
    int address, size;
};
constexpr Field kProgress[] = {
    {0xFF42, 2},    // StageIndex
    {0xFF0D, 1},    // the difficulty being played
    {0xFF0F, 1},    // ... and the one chosen on the options screen
    {0xFF0E, 1},    // the control setting
    {0xF22C, 4},    // score
    {0xF282, 4},    // the score for the next try
    {0xF324, 2},    // tries
    {0xFF40, 1},    // continues + 1
    {0xFF41, 1},    // ... have been set
    {0xF322, 2},    // power
    {0xF320, 2},    // items to throw
    {0xF415, 1},    // the game has begun (0 at its first stage: tries and power are set there)
    {0xF414, 1},    // a level was completed: power is refilled
    {0xF423, 1},    // a part was finished: power is kept
    {0xFF4B, 1},    // the Library's two gems
    {0xFF4C, 1},
    {0xFF29, 1},    // a Hardcore game (from format 2 on)
};
constexpr int progress_size()
{
    int n = 0;
    for (const Field& f : kProgress)
        n += f.size;
    return n;
}

// The file: "COISLOT" 0, the format's version, the rest's size and CRC, then the fields below.
constexpr char kMagic[8] = {'C', 'O', 'I', 'S', 'L', 'O', 'T', 0};
constexpr uint32_t kVersion = 2;
constexpr int kProgressAdded2 = 1;                  // bytes of kProgress that format 1 doesn't have
constexpr int kStoredWidth = 320, kStoredHeight = 240;  // the picture's size

enum class Kind { Empty, Good, Damaged, OtherRom, Newer };

struct Slot {
    Kind kind = Kind::Empty;
    uint32_t game = 0;
    int64_t time = 0;
    uint8_t progress[progress_size()] = {};
    Picture picture;
    unsigned version = 0;                           // (of the picture, for its texture)
    int stage() const { return stage_number(progress[0] << 8 | progress[1]); }
    int difficulty() const { return progress[3]; }
    bool hardcore() const { return progress[progress_size() - 1] != 0; }
};

std::string g_folder;
uint64_t g_cartridge = 0;
Slot g_slots[kSlots];
bool g_resave = false;                              // the next stage start saves (see rewound)
const char* g_notice = nullptr;

// The picture still to take: of slot g_picture_slot's game, once g_picture_wait frames of play
// have been shown (the stage has faded in).
int g_picture_slot = -1, g_picture_wait = 0;
bool g_picture_due = false;
constexpr int kPictureWait = 75;

uint32_t crc32(const uint8_t* p, size_t n)
{
    uint32_t crc = ~0u;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
    }
    return ~crc;
}

std::filesystem::path slot_path(int slot)
{
    return std::filesystem::u8path(g_folder + "slot" + std::to_string(slot + 1) + ".save");
}

void read_slot(int slot)
{
    Slot& s = g_slots[slot];
    const unsigned version = s.version + 1;
    s = Slot{};
    s.version = version;
    if (g_folder.empty())
        return;
    std::ifstream file(slot_path(slot), std::ios::binary);
    if (!file)
        return;
    const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    StateReader r(data.data(), data.size());
    char magic[8];
    r.bytes(magic, sizeof(magic));
    const uint32_t format = r.get<uint32_t>(), size = r.get<uint32_t>(), crc = r.get<uint32_t>();
    s.kind = Kind::Damaged;
    if (!r.ok() || std::memcmp(magic, kMagic, sizeof(magic)) != 0)
        return;
    if (format > kVersion) {
        s.kind = Kind::Newer;
        return;
    }
    if (size != r.left() || crc32(data.data() + (data.size() - size), size) != crc)
        return;
    const uint64_t cartridge = r.get<uint64_t>();
    s.game = r.get<uint32_t>();
    s.time = r.get<int64_t>();
    r.bytes(s.progress, sizeof(s.progress) - (format < 2 ? kProgressAdded2 : 0));
    s.picture.width = r.get<uint16_t>();
    s.picture.height = r.get<uint16_t>();
    const size_t bytes = (size_t)s.picture.width * s.picture.height * 3;
    if (!r.ok() || r.left() != bytes || s.stage() == 0 || s.difficulty() > 2 || s.game == 0) {
        s.picture = Picture{};
        return;
    }
    s.picture.rgb.resize(bytes);
    r.bytes(s.picture.rgb.data(), bytes);
    s.kind = cartridge == g_cartridge ? Kind::Good : Kind::OtherRom;
}

bool write_slot(int slot)
{
    const Slot& s = g_slots[slot];
    StateWriter body;
    body.put(g_cartridge);
    body.put(s.game);
    body.put(s.time);
    body.bytes(s.progress, sizeof(s.progress));
    body.put((uint16_t)s.picture.width);
    body.put((uint16_t)s.picture.height);
    body.bytes(s.picture.rgb.data(), s.picture.rgb.size());
    StateWriter w;
    w.bytes(kMagic, sizeof(kMagic));
    w.put(kVersion);
    w.put((uint32_t)body.data.size());
    w.put(crc32(body.data.data(), body.data.size()));
    w.bytes(body.data.data(), body.data.size());
    if (g_folder.empty())
        return false;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(g_folder), ec);
    const std::filesystem::path path = slot_path(slot);
    std::filesystem::path temp = path;
    temp += ".new";                                 // (a crash mid-write leaves the old save)
    {
        std::ofstream f(temp, std::ios::binary | std::ios::trunc);
        f.write(reinterpret_cast<const char*>(w.data.data()), (std::streamsize)w.data.size());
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

void clear_game(Bus& bus)
{
    std::fill(bus.ram + kGameSlot, bus.ram + kGameId + 4, (uint8_t)0);
}

void clear_scratch(Bus& bus)
{
    std::fill(bus.ram + kScratch, bus.ram + kScratchEnd, (uint8_t)0);
}

// --- The screens' text -------------------------------------------------------

constexpr int kRows = 28, kColumns = 40;
constexpr int kBoxColumn = 5, kBoxWidth = 34;
constexpr int kSlotHeight = 8, kChoiceHeight = 5;   // a slot's box, and one for a single line
constexpr int kSlotRows[3] = {1, 10, 19};           // the slots' boxes
constexpr int kChoiceRows[kFirstRows] = {2, 8, 14, 20};    // the first screen's
constexpr int kSureRows[3] = {1, 12, 19};           // the slot to be replaced, No, Yes
constexpr int kGrey = 0x6000;                       // palette line 3 (save_slots.asm)
constexpr int kPictureColumn = 21;

// Text at a height in game pixels, a multiple of 4. Plane B, scrolled up 4 pixels, has the
// lines between plane A's rows.
void put(Bus& bus, int y, int column, const std::string& text, int attributes = 0)
{
    const int map = y % 8 ? kMap + kRows * kColumns * 2 : kMap, row = (y + 4) / 8;
    for (char c : text) {
        int tile = 0x0F;                            // a blank
        if (c >= '0' && c <= '9') tile = 0x10 + (c - '0');
        else if (c >= 'A' && c <= 'Z') tile = 0x1A + (c - 'A');
        else if (c == '?') tile = 0x34;
        else if (c == '-') tile = 0x3A;
        else if (c == ':') tile = 0x3B;
        else if (c == '.') tile = 0x36;
        else if (c == '<') tile = 0x01;            // (save_slots.asm's arrows)
        else if (c == '>') tile = 0x02;
        set_word(bus, map + (row * kColumns + column++) * 2, tile | attributes);
    }
}

void put_centred(Bus& bus, int y, const std::string& text, int attributes = 0)
{
    put(bus, y, kBoxColumn + (kBoxWidth - (int)text.size()) / 2, text, attributes);
}

// Mickey's height on his swing beside the middle of a screen's box (his object's Y: his feet).
int mickey_y(int screen, int row)
{
    if (screen > Options)
        return time_attack::cursor_y(screen, row);
    const int middle = screen == First ? kChoiceRows[row] * 8 + kChoiceHeight * 4
                     : screen == Sure && row > 0 ? kSureRows[row] * 8 + kChoiceHeight * 4
                                                 : kSlotRows[row] * 8 + kSlotHeight * 4;
    return middle + 24;
}

// A box with the thin border of Boss Rush's tick box: the Difficulty sign's edges (tiles
// $17B-$186 along the top, $187 and $189 at the sides; palette line 2), upside down below.
void box(Bus& bus, int row, int height)
{
    auto cell = [&](int r, int c, int v) { set_word(bus, kMap + ((row + r) * kColumns + kBoxColumn + c) * 2, v); };
    for (int c = 0; c < kBoxWidth; c++) {
        const int tile = c == 0 ? 0x17B : c == kBoxWidth - 1 ? 0x186 : 0x17C + (c - 1) % 10;
        cell(0, c, 0x4000 | tile);
        cell(height - 1, c, 0x5000 | tile);
    }
    for (int r = 1; r < height - 1; r++) {
        cell(r, 0, 0x4187);
        cell(r, kBoxWidth - 1, 0x4189);
    }
}

std::string upper(std::string s)
{
    for (char& c : s)
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
    return s;
}

void slot_box(Bus& bus, int row, const Slot& s, bool choosable)
{
    box(bus, row, kSlotHeight);
    const int grey = choosable ? 0 : kGrey, middle = row * 8 + kSlotHeight * 4;
    switch (s.kind) {
    case Kind::Empty:
        put_centred(bus, middle - 4, "EMPTY", grey);
        return;
    case Kind::Damaged:
        put_centred(bus, middle - 4, "THIS SAVE IS DAMAGED", grey);
        return;
    case Kind::OtherRom:
        put_centred(bus, middle - 12, "THIS SAVE IS FROM", grey);
        put_centred(bus, middle, "ANOTHER ROM", grey);
        return;
    case Kind::Newer:
        put_centred(bus, middle - 12, "THIS SAVE IS FROM A", grey);
        put_centred(bus, middle, "NEWER VERSION", grey);
        return;
    case Kind::Good:
        break;
    }
    const int left = kBoxColumn + 2;
    std::string name;
    for (const Level& level : kLevels)
        if (s.stage() >= level.first && s.stage() <= level.last)
            name = upper(level.name);
    std::vector<std::string> lines;
    if (name.size() > 13) {                         // THE ENCHANTED / FOREST
        const size_t space = name.rfind(' ', 13);
        lines = {name.substr(0, space), name.substr(space + 1)};
    } else {
        lines = {name};
    }
    lines.push_back("STAGE " + std::to_string(s.stage()));
    static const char* const kDifficulties[3] = {"NORMAL", "HARD", "PRACTICE"};
    lines.push_back(s.hardcore() ? "HARDCORE" : kDifficulties[s.difficulty()]);
    for (size_t i = 0; i < lines.size(); i++)       // 12 pixels apart
        put(bus, middle - (lines.size() > 3 ? 20 : 16) + 12 * (int)i, left, lines[i]);
    const std::time_t t = (std::time_t)s.time;
    if (const std::tm* tm = std::localtime(&t)) {
        static const char* const kMonths[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                                "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
        char text[16];
        std::snprintf(text, sizeof(text), "%02d %s", tm->tm_mday, kMonths[tm->tm_mon % 12]);
        put(bus, middle - 8, 31, text);
        std::snprintf(text, sizeof(text), "%02d:%02d", tm->tm_hour, tm->tm_min);
        put(bus, middle + 4, 31, text);
    }
}

bool any_to_load()
{
    return std::any_of(std::begin(g_slots), std::end(g_slots), [](const Slot& s) { return s.kind == Kind::Good; });
}

// Whether the cursor can stop on a row of the screen.
bool choosable(int screen, int row)
{
    switch (screen) {
    case First: return row != 1 || any_to_load();
    case LoadSlots: return g_slots[row].kind == Kind::Good;
    case Sure: return row > 0;
    default: return true;
    }
}

void draw_screen(Bus& bus)
{
    const int screen = bus.ram[kScreen];
    std::fill(bus.ram + kMap, bus.ram + kMap + 2 * kRows * kColumns * 2, (uint8_t)0);
    set_word(bus, kCameraB, 4);
    if (screen == First) {
        static const char* const kChoices[kFirstRows] = {"NEW GAME", "LOAD GAME", "NO SAVE", "TIME ATTACK"};
        for (int i = 0; i < kFirstRows; i++) {
            box(bus, kChoiceRows[i], kChoiceHeight);
            put_centred(bus, kChoiceRows[i] * 8 + kChoiceHeight * 4 - 4, kChoices[i], choosable(First, i) ? 0 : kGrey);
        }
    } else if (screen == Sure) {
        slot_box(bus, kSureRows[0], g_slots[(bus.ram[kChosenSlot] - 1) % kSlots], true);
        put_centred(bus, 80, "ARE YOU SURE?");
        for (int i = 1; i < 3; i++) {
            box(bus, kSureRows[i], kChoiceHeight);
            put_centred(bus, kSureRows[i] * 8 + kChoiceHeight * 4 - 4, i == 1 ? "NO" : "YES");
        }
    } else {
        for (int i = 0; i < kSlots; i++)
            slot_box(bus, kSlotRows[i], g_slots[i], choosable(screen, i));
    }
    bus.ram[kDirty] = 1;
}

// Sends Mickey to a row (the game's own swing, state 4 of his object). The swing speeds up, then
// slows down by 1/8 pixel a frame over the last 14: from rest less than 28 pixels away it would
// stop short and bounce for ever (the game's rows are never that close; the first screen's and
// the slots' are), so a short one starts with the speed that takes it there.
void move_to(Bus& bus, int row)
{
    screen::swing_to(bus, row, mickey_y(bus.ram[kScreen], row));
}

void show(Bus& bus, Screen screen, int row)
{
    bus.ram[kScreen] = screen;
    if (screen == First || screen == NewSlots)
        bus.ram[kChosenSlot] = 0;
    draw_screen(bus);
    if (bus.ram[kRow] != row || word(bus, kMickey + 0x36) != mickey_y(screen, row))
        move_to(bus, row);
}

int newest_slot()
{
    int best = 0;
    for (int i = 0; i < kSlots; i++)
        if (g_slots[i].kind == Kind::Good && (g_slots[best].kind != Kind::Good || g_slots[i].time > g_slots[best].time))
            best = i;
    return best;
}

int first_empty_slot()
{
    for (int i = 0; i < kSlots; i++)
        if (g_slots[i].kind == Kind::Empty)
            return i;
    return newest_slot();
}

// To the game's options screen, with the new game's slot chosen (0: No Save).
void to_options(Bus& bus, int slot)
{
    bus.ram[kChosenSlot] = (uint8_t)slot;
    bus.ram[kScreen] = Options;
    set_word(bus, kCameraB, 0);
    set_word(bus, kState, 0x08);
}

// Back to the title: as the game itself goes there from the demo (DemoPlayback: RAM cleared,
// GameState $04), then past the story's pages to the logo.
void to_title(Bus& bus)
{
    std::fill(bus.ram, bus.ram + 0xFB00, (uint8_t)0);
    clear_scratch(bus);
    bus.ram[kToTitle] = 1;
    set_word(bus, kState, 0x04);
}

// Straight to the start of the saved stage, as the options screen's Start goes to a game's.
void load(Bus& bus, int slot)
{
    const Slot& s = g_slots[slot];
    const uint8_t* p = s.progress;
    for (const Field& f : kProgress)
        for (int i = 0; i < f.size; i++)
            bus.ram[f.address + i] = *p++;
    set_word(bus, kCameraB, 0);
    bus.ram[0xF424] = 0;                            // the stage's music starts
    bus.ram[0xF40A] = 0;                            // no demo
    bus.ram[0xFF1E] = 0;                            // no Boss Rush
    bus.ram[0xFF28] = bus.ram[0xFF29];              // HARDCORE as the options screen's choice too, or not
    clear_scratch(bus);
    bus.ram[kGameSlot] = (uint8_t)(slot + 1);
    set_long(bus, kGameId, s.game);
    set_word(bus, kState, 0x0C);
}

void run_screen(Bus& bus)
{
    const Screen screen = (Screen)bus.ram[kScreen];
    const int rows = screen == First ? kFirstRows : 3;
    const int row = bus.ram[kRow] % rows;
    const uint8_t pressed = bus.ram[kPressed], held = bus.ram[kHeld];
    if (pressed & BTN_B) {
        switch (screen) {
        case First: to_title(bus); break;
        case Sure: {
            const int slot = bus.ram[kChosenSlot] - 1;
            show(bus, NewSlots, slot);
            break;
        }
        default: show(bus, First, screen == LoadSlots ? 1 : 0); break;
        }
        return;
    }
    if (pressed & (BTN_C | BTN_START)) {
        if (!choosable(screen, row))
            return;
        switch (screen) {
        case First:
            for (int i = 0; i < kSlots; i++)
                read_slot(i);
            if (row == 3)
                time_attack::open_menu(bus);
            else if (row == 2)
                to_options(bus, 0);
            else if (row == 0)
                show(bus, NewSlots, first_empty_slot());
            else if (any_to_load())
                show(bus, LoadSlots, newest_slot());
            else
                show(bus, First, 0);
            break;
        case NewSlots:
            if (g_slots[row].kind == Kind::Empty) {
                to_options(bus, row + 1);
            } else {
                bus.ram[kChosenSlot] = (uint8_t)(row + 1);
                show(bus, Sure, 1);
            }
            break;
        case LoadSlots:
            read_slot(row);
            if (g_slots[row].kind == Kind::Good)
                load(bus, row);
            else
                show(bus, any_to_load() ? LoadSlots : First, any_to_load() ? newest_slot() : 0);
            break;
        case Sure:
            if (row == 2)
                to_options(bus, bus.ram[kChosenSlot]);
            else
                show(bus, NewSlots, bus.ram[kChosenSlot] - 1);
            break;
        default:
            break;
        }
        return;
    }
    // Up and down: a press any time, or held once he has arrived, as on the options screen; round
    // from the last row to the first, past what can't be chosen.
    const uint8_t direction = (bus.ram[kMickey + 3] == 4 ? pressed : held | pressed) & (BTN_UP | BTN_DOWN);
    if (direction == BTN_UP || direction == BTN_DOWN) {
        int to = row;
        do
            to = (to + (direction == BTN_UP ? rows - 1 : 1)) % rows;
        while (to != row && !choosable(screen, to));
        if (to != row)
            move_to(bus, to);
    }
}

// Start on the options screen: the new game gets its slot, unless it is a Boss Rush, which
// never saves. What the slot holds stays until the first stage's start.
void begin_game(Bus& bus)
{
    const int slot = bus.ram[kScreen] == Options ? bus.ram[kChosenSlot] : 0;
    clear_scratch(bus);
    if (slot < 1 || slot > kSlots || bus.ram[0xFF1E])
        return;
    std::random_device random;
    uint32_t id = 0;
    while (id == 0 || std::any_of(std::begin(g_slots), std::end(g_slots), [&](const Slot& s) { return s.game == id; }))
        id = (uint32_t)random();
    bus.ram[kGameSlot] = (uint8_t)slot;
    set_long(bus, kGameId, id);
}

// A level start: saves, unless it is the same stage again (a try or a continue used: the save
// keeps what the player had when they reached it).
void stage_start(Bus& bus)
{
    g_picture_slot = -1;
    const int slot = bus.ram[kGameSlot] - 1;
    const uint32_t game = long_at(bus, kGameId);
    if (!g_on || g_quiet || slot < 0 || slot >= kSlots || game == 0)
        return;
    if (bus.ram[0xF40A] || bus.ram[0xFF1E] || (bus.ram[0xF40F] & 1))
        return;                                     // the demo, Boss Rush; after a lost try
    const int stage = stage_number(word(bus, 0xFF42));
    if (stage == 0)
        return;
    Slot& s = g_slots[slot];
    if (s.kind == Kind::Good && s.game == game && s.stage() == stage && !g_resave)
        return;
    g_resave = false;
    const Slot old = s;
    s.kind = Kind::Good;
    s.game = game;
    s.time = (int64_t)std::time(nullptr);
    uint8_t* p = s.progress;
    for (const Field& f : kProgress)
        for (int i = 0; i < f.size; i++)
            *p++ = bus.ram[f.address + i];
    s.picture = Picture{};
    s.version++;
    if (!write_slot(slot)) {
        s = old;
        g_notice = "Could not save to the save slot";
        std::fprintf(stderr, "Could not write %s\n", slot_path(slot).u8string().c_str());
        return;
    }
    std::printf("Saved stage %d in save slot %d\n", stage, slot + 1);
    g_picture_slot = slot;
    g_picture_wait = kPictureWait;
}

// A Hardcore game's one try is lost: its save goes at that moment (not after the fall or at the
// game over, which the player could quit before). The game's own save only: the slot may still
// hold another, if this one couldn't be written.
void hardcore_lost(Bus& bus)
{
    const int slot = bus.ram[kGameSlot] - 1;
    const uint32_t game = long_at(bus, kGameId);
    clear_game(bus);
    g_picture_slot = -1;
    if (slot < 0 || slot >= kSlots || game == 0)
        return;
    read_slot(slot);
    if (g_slots[slot].kind != Kind::Good || g_slots[slot].game != game)
        return;
    std::error_code ec;
    std::filesystem::remove(slot_path(slot), ec);
    if (ec) {
        g_notice = "Could not delete the Hardcore save";
        std::fprintf(stderr, "Could not delete %s\n", slot_path(slot).u8string().c_str());
        return;
    }
    read_slot(slot);
    std::printf("Hardcore game over: deleted save slot %d\n", slot + 1);
}

// The stage's picture, once it has faded in.
void picture_frame(Bus& bus, int state)
{
    g_picture_due = false;
    if (g_picture_slot < 0)
        return;
    if (long_at(bus, kGameId) != g_slots[g_picture_slot].game || (state != 0x0C && state != 0x0E)) {
        g_picture_slot = -1;
    } else if (state == 0x0E && !(bus.ram[0xF41D] & 1)) {
        if (g_picture_wait > 0)
            g_picture_wait--;
        else
            g_picture_due = true;
    }
}

}  // namespace

void init(const std::string& folder, uint64_t cartridge)
{
    g_folder = folder;
    g_cartridge = cartridge;
    for (int i = 0; i < kSlots; i++)
        read_slot(i);
}

void main_loop(Bus& bus)
{
    // With Save Slots off and nothing of it in the machine, nothing is touched.
    if (!g_on && !bus.ram[kScreen] && !bus.ram[kGameSlot])
        return;
    const int state = word(bus, kState);
    picture_frame(bus, state);
    switch (state) {
    case 0x00: case 0x02:                           // the Sega logo
        clear_scratch(bus);
        clear_game(bus);
        break;
    case 0x04: case 0x06:                           // the story's pages, the title
        bus.ram[kScreen] = None;
        clear_game(bus);
        if (state == 0x06 && bus.ram[kToTitle]) {   // back from the first screen: to the logo
            bus.ram[kToTitle] = 0;
            bus.ram[kPressed] |= BTN_START;
        }
        break;
    case 0x08:                                      // the options screen, about to be set up
        clear_game(bus);
        if (bus.ram[kScreen] > Options) {
            break;                                  // Time Attack's screens (time_attack.cpp)
        } else if (!g_on) {
            clear_scratch(bus);
        } else if (bus.ram[kScreen] != Options) {
            for (int i = 0; i < kSlots; i++)
                read_slot(i);
            clear_scratch(bus);
            const int row = any_to_load() ? 1 : 0;
            bus.ram[kRow] = (uint8_t)row;
            set_word(bus, kCursorY, mickey_y(First, row));
            bus.ram[kScreen] = First;
            draw_screen(bus);
        }
        break;
    case 0x0A:
        if (bus.ram[kScreen] >= First && bus.ram[kScreen] <= Sure) {
            if (g_on)
                run_screen(bus);
            else
                to_options(bus, 0);                 // switched off in the menu meanwhile
        }
        break;
    case 0x0C: case 0x28:                           // a level start, or a new game's story
        if (bus.ram[kScreen])
            begin_game(bus);
        if (state == 0x0C)
            stage_start(bus);
        break;
    case 0x0E:                                      // level play
        if (bus.ram[kGameSlot] && bus.ram[0xFF29] && (int16_t)word(bus, 0xF324) <= 0)
            hardcore_lost(bus);
        break;
    default:
        break;
    }
}

uint32_t game_id(const Bus& bus)
{
    return bus.ram[kGameSlot] ? long_at(bus, kGameId) : 0;
}

void rewound(Bus& bus)
{
    const int slot = bus.ram[kGameSlot] - 1;
    const uint32_t game = long_at(bus, kGameId);
    if (slot < 0 || slot >= kSlots || game == 0)
        return;
    const Slot& s = g_slots[slot];
    const int stage = stage_number(word(bus, 0xFF42));
    // Back before the stage saved: reaching its start again is a new arrival (not a try or a
    // continue used), so it saves what the player has then.
    if (s.kind == Kind::Good && s.game == game && stage != s.stage())
        g_resave = true;
}

void state_loaded(Bus& bus, uint32_t before)
{
    g_resave = false;
    g_picture_slot = -1;
    g_picture_due = false;
    const uint32_t id = game_id(bus);
    const int slot = bus.ram[kGameSlot] - 1;
    if (id == 0)
        return;
    const bool same = before ? id == before
                             : slot >= 0 && slot < kSlots && g_slots[slot].kind == Kind::Good && g_slots[slot].game == id;
    if (!same)
        clear_game(bus);
}

bool picture_due()
{
    return g_picture_due;
}

void store_picture(const uint8_t* rgb, int width, int height)
{
    g_picture_due = false;
    const int slot = g_picture_slot;
    g_picture_slot = -1;
    if (slot < 0 || width < 1 || height < 1)
        return;
    const int cut = std::min(width, std::max(1, height * kStoredWidth / kStoredHeight)), left = (width - cut) / 2;
    Picture small;
    small.width = kStoredWidth;
    small.height = kStoredHeight;
    small.rgb.resize((size_t)kStoredWidth * kStoredHeight * 3);
    for (int y = 0; y < kStoredHeight; y++)         // each pixel the average of the ones it covers
        for (int x = 0; x < kStoredWidth; x++) {
            const int x0 = left + x * cut / kStoredWidth, x1 = std::max(x0 + 1, left + (x + 1) * cut / kStoredWidth);
            const int y0 = y * height / kStoredHeight, y1 = std::max(y0 + 1, (y + 1) * height / kStoredHeight);
            for (int c = 0; c < 3; c++) {
                int sum = 0;
                for (int sy = y0; sy < y1; sy++)
                    for (int sx = x0; sx < x1; sx++)
                        sum += rgb[((size_t)sy * width + sx) * 3 + c];
                small.rgb[((size_t)y * kStoredWidth + x) * 3 + c] = (uint8_t)(sum / ((x1 - x0) * (y1 - y0)));
            }
        }
    Slot& s = g_slots[slot];
    s.picture = std::move(small);
    s.version++;
    write_slot(slot);
}

std::vector<Shown> shown(const Bus& bus)
{
    std::vector<Shown> list;
    const int screen = bus.ram[kScreen];
    if (word(bus, kState) != 0x0A || screen < NewSlots || screen > Sure || bus.ram[kDirty])
        return list;
    auto add = [&](int slot, int box) {
        if (slot >= 0 && slot < kSlots && g_slots[slot].kind == Kind::Good && !g_slots[slot].picture.rgb.empty())
            list.push_back({slot, kPictureColumn * 8, (kSlotRows[box] + 1) * 8});
    };
    if (screen == Sure)
        add(bus.ram[kChosenSlot] - 1, 0);
    else
        for (int i = 0; i < kSlots; i++)
            add(i, i);
    return list;
}

const Picture& picture(int slot)
{
    return g_slots[slot].picture;
}

unsigned picture_version(int slot)
{
    return g_slots[slot].version;
}

const char* notice()
{
    const char* n = g_notice;
    g_notice = nullptr;
    return n;
}

namespace screen {

void clear(Bus& bus)
{
    std::fill(bus.ram + kMap, bus.ram + kMap + 2 * kRows * kColumns * 2, (uint8_t)0);
    set_word(bus, kCameraB, 4);
}

void put(Bus& bus, int y, int column, const std::string& text, int attributes)
{
    save_slots::put(bus, y, column, text, attributes);
}

void put_centred(Bus& bus, int y, const std::string& text, int attributes)
{
    save_slots::put_centred(bus, y, text, attributes);
}

void box(Bus& bus, int row, int height)
{
    save_slots::box(bus, row, height);
}

void drawn(Bus& bus)
{
    bus.ram[kDirty] = 1;
}

void swing_to(Bus& bus, int row, int y)
{
    const int away = std::abs(y - (int16_t)word(bus, kMickey + 0x14));
    const double speed = away < 32 ? 0.5 * std::sqrt(std::min(away, 14)) + 0.25 : 0;
    bus.ram[kRow] = (uint8_t)row;
    set_word(bus, kMickey + 0x36, y);
    set_long(bus, kMickey + 0x1C, (uint32_t)(speed * 65536));
    bus.ram[kMickey + 3] = 4;
}

void back_to_first(Bus& bus, int row)
{
    show(bus, First, row);
}

}  // namespace screen

}  // namespace save_slots
