// Extra Sound Channels (Enhancements > Audio): the game's sound effects, each on sound chips of
// its own, so that no effect is dropped, cut off by another or takes a channel from the music.
// A voice is a Z80, a YM2612 and a PSG running the game's own driver, which is given just the
// one effect. See docs/sound.md.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "opn2.h"
#include "psg.h"

extern "C" {
#include "z80.h"
}

class Bus;
class StateWriter;
class StateReader;

// The Z80 in save states (the main Z80 and the voices').
void save_z80(StateWriter& w, const z80& cpu);
void load_z80(StateReader& r, z80& cpu);

class EffectVoice : public ymfm::ymfm_interface {
public:
    explicit EffectVoice(Bus& bus);

    void boot();                        // the driver started and idle, ready for an effect
    void copy(EffectVoice& ready);      // becomes a booted voice's copy
    void start(uint8_t effect);

    // One sample (at the YM2612's rate) added to `out`, at `gain`; with `both`, what is the same
    // on both sides (not panned) to that instead.
    void sample(double out[2], double gain, bool ladder, bool clean_psg, double psg_steps, double* both = nullptr);

    void save_state(StateWriter& w);
    bool load_state(StateReader& r);

    uint8_t id = 0;                     // the effect; 0: the voice is free
    bool held = false;                  // the game is paused: silent, and goes on where it was
    bool ending = false;                // fading out, to be freed
    bool chime = false;                 // the port's own (an achievement): not the game's, not saved
    bool looping() const { return in_loop; }
    uint8_t ram[0x2000] = {};
    uint16_t game_state = 0;            // the game's state when it started

private:
    void ymfm_set_timer(uint32_t tnum, int32_t duration_in_clocks) override;
    static uint8_t z80_read(void* user, uint16_t address);
    static void z80_write(void* user, uint16_t address, uint8_t value);
    static uint8_t z80_in(z80*, uint8_t) { return 0xFF; }
    static void z80_out(z80*, uint8_t, uint8_t) {}
    void hook_z80();
    void step();                        // the Z80 and the timers, one sample
    bool playing() const;               // the driver still has a track or a request

    Bus& bus;
    z80 cpu{};
    Opn2 ym;
    Psg psg;
    uint16_t bank = 0;
    int32_t timer_clocks[2] = {-1, -1};
    double level = 1;                   // 0-1: fades out and in over a few ms, so nothing clicks
    bool in_loop = false;               // in a sound that loops until released (data command $FD)
    bool tail = false;                  // the driver is done; the last note dies away
    uint32_t tail_samples = 0, quiet_samples = 0;
    double tail_level = 1;
    bool keyed = false;                 // the FM note is held (not released)
    uint8_t fm_address = 0;
};

class EffectVoices {
public:
    explicit EffectVoices(Bus& bus) : bus(bus) {}

    void driver_started();              // the Z80 left reset: the driver in its RAM is fresh
    void clear();                       // power off, or the Z80 held in reset: silent at once

    // The 68000 wrote to the mailbox. True: an effect, taken on a voice (the write must not
    // reach the main driver).
    bool mailbox_write(uint16_t address, uint8_t value);

    void stop_all();                    // the game's stop command, or the end of its fade
    void stop_loops();                  // new music: it ended a loop nobody released; the others ring out

    // Before a main Z80 instruction: notices the driver resetting its playback.
    void watch(const z80& main);

    // An achievement's chime: one of the game's effects on a voice of its own, even with Extra
    // Sound Channels off. The game's stop commands and pause leave it be; save states skip it.
    void play_chime(uint8_t effect);

    bool any() const { return busy > 0; }
    void sample(double out[2], double gain, bool ladder, bool clean_psg, double psg_steps, double* both = nullptr);

    void save_state(StateWriter& w);
    bool load_state(StateReader& r);

    bool enabled = false;
    int peak = 0;                       // statistics: the most voices busy at once
    unsigned started = 0, ended_loops = 0;

private:
    bool ready();                       // the template voice, booted when first needed
    EffectVoice& free_voice();
    bool known_driver() const;

    Bus& bus;
    std::unique_ptr<EffectVoice> booted;
    std::vector<std::unique_ptr<EffectVoice>> voices;
    int busy = 0;
};
