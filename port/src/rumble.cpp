#include "rumble.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <vector>

#include "bus.h"
#include "storm.h"

namespace rumble {

namespace {

constexpr int kMickey = 0xDC00, kP2State = 0xFC10;      // coop.asm's CoopSwapList has the second's layout
constexpr int kSpeedLong = 0x10000;                     // a pixel a frame, in the game's speeds

enum Shape { Flat, Fade };
struct Effect {
    const char* name;
    float low, high;                                    // the heavy and the light motor, 0-1
    int frames;
    Shape shape;
};
constexpr Effect kHurt{"hurt", 0.7f, 0.6f, 15, Flat};
constexpr Effect kLostTry{"lost a try", 1.0f, 0.8f, 36, Fade};
constexpr Effect kBounce{"bounce", 0.25f, 0.4f, 6, Flat};
constexpr Effect kSpring{"spring", 0.45f, 0.35f, 9, Flat};
constexpr Effect kLanding{"hard landing", 0.35f, 0.1f, 6, Flat};
constexpr Effect kThrownHit{"thrown item hits", 0.1f, 0.25f, 5, Flat};
constexpr Effect kPickup{"pickup", 0.0f, 0.2f, 5, Flat};
constexpr Effect kThud{"thud", 0.5f, 0.2f, 9, Fade};
constexpr Effect kBossHit{"boss hit", 0.5f, 0.45f, 9, Flat};
constexpr Effect kExplosion{"boss explosion", 0.6f, 0.4f, 12, Fade};
constexpr Effect kBossBeaten{"boss beaten", 0.6f, 0.5f, 36, Fade};

struct Player {
    bool here = false;                                  // playing (not in a bubble, waiting, out)
    int routine = 0, flashing = 0, power = 0, tries = 0, x = 0, y = 0;
    int32_t speed_y = 0;
    bool ground = false, can_bounce = false;
};

struct Playing {
    Effect effect;
    int left;
};

struct Rolling {
    int id = 0, x = 0, still = 100;                     // still: frames since it last moved
};

struct Motor {
    float low = 0, high = 0;
    void add(float l, float h) { low = std::max(low, l), high = std::max(high, h); }
};

struct {
    bool enabled = false;
    FILE* log = nullptr;
    int frame = 0;                                      // game frames, for the log
    bool known = false;                                 // the values below are the frame before's
    bool waiting = false;                               // the frame before ended with the game waiting
    int stage = -1;
    Player players[2];
    int falling[2] = {};                                // frames at the greatest falling speed
    int since_thud = 1000;
    int since_lost[2] = {1000, 1000};
    int shake_v = 0, shake_h = 0;                       // the game's shake timers
    bool shaking_v = false, shaking_h = false;          // it began here (not in a loaded state)
    bool gem = false, boss_beaten = false;
    bool thrown[5] = {};
    int thrower[5] = {};
    std::map<int, Rolling> rolling;                     // by object slot
    int rolled[2] = {};                                 // frames, for the log
    bool current[2] = {};
    int finale = 0;                                     // frames of the final boss's end
    std::vector<Playing> playing[2];
    Motor level[2];                                     // this frame's
} g;

struct Sent {
    int low = 0, high = 0;
    Uint64 at = 0;
};
std::map<SDL_JoystickID, Sent> g_sent;                  // controllers rumbling now

int word(const uint8_t* p) { return p[0] << 8 | p[1]; }
int32_t lng(const uint8_t* p) { return (int32_t)((uint32_t)word(p) << 16 | (uint32_t)word(p + 2)); }

Player read_player(const uint8_t* ram, int n, bool coop)
{
    Player p;
    if (n == 1 && !coop)
        return p;
    const uint8_t* slot = ram + (n ? kP2State : kMickey);
    p.here = !coop || ram[0xFD68 + n] == 0;             // (CoopStatus)
    p.routine = slot[3];
    p.x = word(slot + 0x10);
    p.y = word(slot + 0x14);
    p.speed_y = lng(slot + 0x1C);
    p.power = word(n ? slot + 72 : ram + 0xF322);
    p.tries = word(n ? slot + 140 : ram + 0xF324);
    p.flashing = n ? slot[120] : ram[0xF446];
    p.ground = (n ? slot[115] : ram[0xF410]) & 1;
    p.can_bounce = n ? slot[113] : ram[0xF40B];
    return p;
}

void play(int who, Effect e, float scale = 1.0f)        // `who`: 0, 1 or 2 (both)
{
    e.low *= scale, e.high *= scale;
    if (g.log)
        std::fprintf(g.log, "%6d %-4s %-18s low %.2f high %.2f, %d frames\n", g.frame,
                     who == 2 ? "all" : who ? "P2" : "P1", e.name, e.low, e.high, e.frames);
    for (int n = 0; n < 2; n++)
        if ((who == 2 || who == n) && g.playing[n].size() < 32)
            g.playing[n].push_back({e, e.frames});
}

void log_line(int who, const char* text)
{
    if (g.log)
        std::fprintf(g.log, "%6d %-4s %s\n", g.frame, who == 2 ? "all" : who ? "P2" : "P1", text);
}

// Whether anything is wanted of the level now: level play, not the demo.
bool in_play(const uint8_t* ram)
{
    return word(ram + 0xF300) == 0x0E && !ram[0xF40A];
}

void player_events(int n, const Player& was, const Player& now, bool spring_sound)
{
    if (!was.here || !now.here) {
        // His death is told by what he was before it: coop.asm takes the player out of play as
        // it begins.
        if (was.here && now.power == 0 && was.power > 0 && g.since_lost[n] > 90) {
            g.since_lost[n] = 0;
            play(n, kLostTry);
        }
        g.falling[n] = 0;
        return;
    }
    const auto dying = [](int routine) { return routine >= 31 && routine <= 34; };
    const bool lost = (now.power == 0 && was.power > 0) || now.tries < was.tries || (dying(now.routine) && !dying(was.routine));
    if (lost && g.since_lost[n] > 90) {
        g.since_lost[n] = 0;
        play(n, kLostTry);
    } else if (!lost && now.flashing > was.flashing + 8 && now.flashing <= 0x5B)
        play(n, kHurt);                                 // ($5B or $52; out of a bubble $78)

    if (!lost && !g.finale && (now.power > was.power || now.tries > was.tries))
        play(n, kPickup);

    // Up from falling in one frame: a bounce (MickeyBounce: -$32000, -$62000 with jump held),
    // or stage 7's springs (-$62000, with their sound).
    const bool up = now.speed_y < -2 * kSpeedLong && now.speed_y < was.speed_y - 3 * kSpeedLong;
    if (up && spring_sound)
        play(n, kSpring);
    else if (up && !was.ground && was.speed_y > 0 && was.can_bounce)
        play(n, kBounce);

    // Landing after a while at the greatest falling speed: from higher than any jump or bounce
    // goes (the highest bounce only just reaches it).
    if (now.ground && !was.ground && g.falling[n] >= 8)
        play(n, kLanding);
    g.falling[n] = !now.ground && now.speed_y >= 6 * kSpeedLong - 0x1000 ? g.falling[n] + 1 : 0;

    const bool current = now.routine == 45 || now.routine == 46;
    if (current)
        g.level[n].add(0.3f, 0.1f);
    if (current != g.current[n])
        log_line(n, current ? "current: carried" : "current: let go");
    g.current[n] = current;
}

// The game's screen shake: a countdown ($FFF362 up and down, $FFF364 sideways) whose size is a
// sixteenth of it.
void shake(int timer, int& was, bool& on, const char* name)
{
    if (timer > was) {
        if (!on && g.log)
            std::fprintf(g.log, "%6d all  %s, %d frames\n", g.frame, name, timer);
        on = true;
    }
    if (timer == 0)
        on = false;
    if (on) {
        const float f = 0.3f + 0.6f * std::min(1.0f, timer / 40.0f);
        for (Motor& m : g.level)
            m.add(f, f * 0.45f);
    }
    was = timer;
}

// Stage 2's and the Library's giant apples and stage 24's boulders, while they roll.
void rolling(const uint8_t* ram)
{
    float strength[2] = {};
    std::map<int, Rolling> seen;
    const int camera_x = (int16_t)word(ram + 0xFA84), camera_y = (int16_t)word(ram + 0xFA80);
    for (int at = 0xD000; at < 0xDC00; at += 0x40) {
        const int id = word(ram + at);
        if (id != 0x54 && id != 0x57 && id != 0x4C)
            continue;
        const int x = (int16_t)word(ram + at + 0x10), y = (int16_t)word(ram + at + 0x14);
        Rolling& now = seen[at] = {id, x};
        const auto before = g.rolling.find(at);
        if (before == g.rolling.end() || before->second.id != id)
            continue;
        const int moved = std::abs(x - before->second.x);
        now.still = moved && moved <= 12 ? 0 : before->second.still + 1;
        if (now.still > 4 || x < camera_x - 72 || x > camera_x + 392 || y < camera_y - 16 || y > camera_y + 240)
            continue;
        for (int n = 0; n < 2; n++)
            if (g.players[n].here) {
                const float d = std::hypot((float)(x - g.players[n].x), (float)(y - g.players[n].y));
                strength[n] = std::max(strength[n], 0.25f - 0.15f * std::min(1.0f, d / 200.0f));
            }
    }
    g.rolling = std::move(seen);
    for (int n = 0; n < 2; n++) {
        g.level[n].add(strength[n], strength[n] * 0.3f);
        if (strength[n] > 0 && !g.rolled[n])
            log_line(n, "rolling: starts");
        else if (strength[n] <= 0 && g.rolled[n])
            log_line(n, "rolling: stops");
        g.rolled[n] = strength[n] > 0;
    }
}

// The final boss shaking apart after the last hit (Mizrabel, object $E1, routines $10-$11), then the
// fade to white (objects $E2, $E9, $EC, $CF with their byte $29 set) until the scene changes.
void finale(const uint8_t* ram)
{
    bool on = false;
    if (word(ram + 0xFF42) == 27)
        for (int at = 0xD000; at < 0xDC00; at += 0x40) {
            const int id = word(ram + at);
            on |= id == 0xE1 && ram[at + 3] >= 0x10;
            on |= (id == 0xE2 || id == 0xE9 || id == 0xD0) && g.finale > 0;
        }
    if (on != (g.finale > 0))
        log_line(2, on ? "final boss's end: starts" : "final boss's end: stops");
    g.finale = on ? g.finale + 1 : 0;
    if (on) {
        const float f = 0.3f + 0.5f * std::min(1.0f, g.finale / 300.0f);
        for (Motor& m : g.level)
            m.add(f, f * 0.6f);
    }
}

void clear()
{
    for (int n = 0; n < 2; n++) {
        g.playing[n].clear();
        g.level[n] = Motor{};
    }
}

// Nothing is known of the frame before.
void forget()
{
    g.known = false;
    g.shaking_v = g.shaking_h = false;
    g.rolling.clear();
    g.finale = 0;
    for (int n = 0; n < 2; n++) {
        g.falling[n] = g.rolled[n] = 0;
        g.current[n] = false;
        g.since_lost[n] = 1000;
    }
}

}  // namespace

void set_enabled(bool on) { g.enabled = on; }

bool open_log(const std::string& path)
{
    g.log = std::fopen(path.c_str(), "w");
    return g.log != nullptr;
}

void reset()
{
    forget();
    clear();
    storm::take_clap();
}

void frame(Bus& bus)
{
    const int requests = bus.sfx_request_count;
    bus.sfx_request_count = 0;
    g.frame++;
    const float clap = storm::take_clap();
    if (!g.enabled && !g.log) {
        if (g.known)
            reset();
        return;
    }
    for (Motor& m : g.level)
        m = Motor{};
    const uint8_t* ram = bus.ram;
    if (!in_play(ram)) {
        if (g.known)
            forget();
        if (ram[0xF40A])
            clear();
    } else if (ram[0xF41D] & 1) {                       // paused: what was playing is dropped
        clear();
        return;
    } else if (ram[0xF400]) {                           // (the game waits for the vertical blank: a lag frame's
                                                        // unfinished work is left for the next)
        const bool coop = ram[0xFC00] != 0;
        const int stage = word(ram + 0xFF42);
        bool heard[256] = {};
        for (int i = 0; i < requests; i++)
            heard[bus.sfx_requests[i]] = true;

        Player now[2] = {read_player(ram, 0, coop), read_player(ram, 1, coop)};
        const bool fresh = !g.known || g.stage != stage;
        const int timer_v = word(ram + 0xF362), timer_h = word(ram + 0xF364);
        const bool gem = ram[0xF44F], beaten = ram[0xF451];
        if (fresh) {
            forget();
            g.shake_v = timer_v, g.shake_h = timer_h;
        }
        bool thrown_hit = false;
        int thrower = 0;
        for (int i = 0; i < 5; i++) {
            const uint8_t* item = ram + 0xDC40 + i * 0x40;
            const bool is = word(item) == 2;
            if (is && !g.thrown[i]) {                   // thrown now: by the player it is at
                g.thrower[i] = 0;
                if (now[1].here) {
                    const int x = word(item + 0x10), y = word(item + 0x14);
                    const auto far_from = [&](const Player& p) { return std::abs(p.x - x) + std::abs(p.y - y); };
                    g.thrower[i] = far_from(now[1]) < far_from(now[0]);
                }
            } else if (!is && g.thrown[i] && !word(item)) {
                thrown_hit = true, thrower = g.thrower[i];
            }
            g.thrown[i] = is;
        }
        if (!fresh) {
            for (int n = 0; n < 2; n++) {
                g.since_lost[n]++;
                player_events(n, g.players[n], now[n], heard[0xAD]);
            }
            if (thrown_hit && !beaten && (heard[0xA8] || heard[0xA9]))
                play(thrower, kThrownHit);
            if (gem && !g.gem)
                play(2, kPickup);
            // A heavy thing has landed. One that rolls asks for the sound again and again, in bursts:
            // only the first counts (rolling() goes on from there).
            if (heard[0xB2]) {
                if (g.since_thud >= 8)
                    play(2, kThud);
                g.since_thud = 0;
            } else {
                g.since_thud++;
            }
            if (heard[0xBE])
                play(2, kBossHit);
            if (heard[0xBC])
                play(2, kExplosion);
            const bool boss_stage = stage == 4 || stage == 8 || stage == 12 || stage == 22 || stage == 26;
            if (beaten && !g.boss_beaten && boss_stage)
                play(2, kBossBeaten);
            if (clap > 0) {                             // stage 4's thunder: the clap, then a low roll
                const float loud = std::clamp((clap - 0.55f) / 0.45f, 0.0f, 1.0f);
                play(2, {"thunder", 0.25f + 0.45f * loud, 0.15f + 0.3f * loud, 24, Fade});
                play(2, {"thunder roll", 0.15f + 0.2f * loud, 0.05f, 60 + (int)(30 * loud), Fade});
            }
            shake(timer_v, g.shake_v, g.shaking_v, "shake (up and down)");
            shake(timer_h, g.shake_h, g.shaking_h, "shake (sideways)");
            rolling(ram);
            finale(ram);
        }
        g.players[0] = now[0], g.players[1] = now[1];
        g.gem = gem, g.boss_beaten = beaten;
        g.stage = stage;
        g.known = true;
    } else {
        bus.sfx_request_count = requests;               // still to be looked at
    }
    for (int n = 0; n < 2; n++) {
        for (Playing& p : g.playing[n]) {
            const float f = p.effect.shape == Fade ? (float)p.left / p.effect.frames : 1.0f;
            g.level[n].add(p.effect.low * f, p.effect.high * f);
            p.left--;
        }
        g.playing[n].erase(std::remove_if(g.playing[n].begin(), g.playing[n].end(), [](const Playing& p) { return p.left <= 0; }),
                           g.playing[n].end());
    }
}

namespace {

constexpr int kSteps = 32;                              // the levels sent: few, so few changes
constexpr Uint32 kHoldMs = 300;                         // a level ends by itself after this,
constexpr Uint64 kAgainMs = 150;                        // so it is sent again as often as this

// (A failure changes nothing: no rumble.)
void send(SDL_JoystickID id, int low, int high, Uint32 ms)
{
    if (SDL_Gamepad* pad = SDL_GetGamepadFromID(id))
        SDL_RumbleGamepad(pad, (Uint16)(low * 0xFFFF / kSteps), (Uint16)(high * 0xFFFF / kSteps), ms);
}

bool SDLCALL background(void*, SDL_Event* event)
{
    if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND || event->type == SDL_EVENT_TERMINATING)
        stop();
    return true;
}

}  // namespace

void output(const SDL_JoystickID player_pads[2], bool allowed, int intensity)
{
    static const bool watched = SDL_AddEventWatch(background, nullptr);
    (void)watched;
    std::map<SDL_JoystickID, std::pair<int, int>> wanted;
    if (allowed && intensity > 0) {
        for (int n = 0; n < 2; n++) {
            const auto step = [&](float f) { return (int)std::lround(std::min(1.0f, f) * intensity / 100.0f * kSteps); };
            const int low = step(g.level[n].low), high = step(g.level[n].high);
            if (player_pads[n] && (low || high)) {
                auto& w = wanted[player_pads[n]];
                w = {std::max(w.first, low), std::max(w.second, high)};
            }
        }
    } else {
        clear();
    }
    const Uint64 now = SDL_GetTicks();
    for (auto it = g_sent.begin(); it != g_sent.end();)
        if (!wanted.count(it->first)) {
            send(it->first, 0, 0, 0);
            it = g_sent.erase(it);
        } else
            ++it;
    for (const auto& [id, w] : wanted) {
        Sent& s = g_sent[id];
        if (w.first == s.low && w.second == s.high && now < s.at + kAgainMs)
            continue;
        send(id, w.first, w.second, kHoldMs);
        s = {w.first, w.second, now};
    }
}

void test_pulse(int intensity)
{
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        const int level = intensity * kSteps / 100;
        for (int i = 0; i < count; i++)
            send(ids[i], level * 7 / 10, level * 7 / 10, 250);
        SDL_free(ids);
    }
}

void stop()
{
    clear();
    for (const auto& [id, s] : g_sent)
        send(id, 0, 0, 0);
    g_sent.clear();
}

bool available()
{
    bool can = false;
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count && !can; i++)
            if (SDL_Gamepad* pad = SDL_GetGamepadFromID(ids[i]))
                can = SDL_GetBooleanProperty(SDL_GetGamepadProperties(pad), SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false);
        SDL_free(ids);
    }
    return can;
}

}  // namespace rumble
