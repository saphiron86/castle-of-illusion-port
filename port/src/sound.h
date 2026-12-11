// Sound: the Z80 running the game's sound driver, the YM2612 (ymfm) and the
// SN76489 PSG. See docs/sound.md for how the game and the driver talk.
#pragma once

#include <cstdint>
#include <vector>

#include "effect_voices.h"
#include "opn2.h"
#include "psg.h"
#include "surround.h"

extern "C" {
#include "z80.h"
}

class Bus;
class StateWriter;
class StateReader;

class Sound : public ymfm::ymfm_interface {
public:
    static constexpr double kZ80Clock = 3579545.0;
    static constexpr double kYmClock = 7670453.0;
    static constexpr int kYmClocksPerSample = 144;

    explicit Sound(Bus& bus);

    void power_on();                // Z80 held in reset, chips cleared

    // Save states (savestate.h): the Z80, the YM2612 (ymfm's own save), the PSG and the
    // timing between them. The output filters' state too, so a load doesn't click.
    void save_state(StateWriter& w);
    bool load_state(StateReader& r);

    int sample_rate() const { return (int)(kYmClock / kYmClocksPerSample); }

    // Advance by `z80_cycles` of time, appending stereo samples to `out`.
    void run(double z80_cycles, std::vector<int16_t>& out);

    // Z80 control lines, driven by the 68000 through $A11100/$A11200.
    void set_reset(bool held);
    void set_bus_requested(bool requested) { bus_requested = requested; }
    void raise_irq() { if (!reset_held) z80_gen_int(&cpu, 0xFF); }
    void clear_irq() { cpu.int_pending = false; }

    void psg_write(uint8_t value) { psg.write(value); }

    // Enhancements > Audio. They change only the output samples, never the chips' state.
    bool clear_fm = false;          // Clear FM: no ladder effect
    bool clean_psg = false;         // Clean PSG: band-limited instead of averaged
    bool low_pass = false;          // Model 1 Low-Pass: the first console's output filter

    // Extra Sound Channels: the game's effects on voices of their own (effect_voices.h).
    EffectVoices voices;
    // The 68000 wrote to Z80 RAM; true: it was an effect a voice took, not for the main driver.
    bool mailbox_write(uint16_t address, uint8_t value) { return !reset_held && voices.mailbox_write(address, value); }

    // Game > Volume (main.cpp sets them; 1 is the full volume, with the output exactly as it
    // is without them). The game's music and effects share the chips' channels, but at any
    // moment a channel is played by one or the other: the driver's effect tracks in Z80 RAM
    // say which, so each channel is mixed at its owner's gain. See docs/sound.md.
    float music_gain = 1.0f, effects_gain = 1.0f;

    // Surround (surround.h): the music and the effects also apart, kParts samples (music L and
    // R, effects panned L and R, effects on both sides; at their gains) added to `parts` for each
    // of the output's frames.
    static constexpr int kParts = Surround::kParts;
    bool apart = false;
    std::vector<float> parts;

    // Statistics for testing: how often each YM2612 timer has expired.
    unsigned timer_expirations[2] = {};
    double lowest_limit = 1;        // the furthest the voices' limiter went down

private:
    // ymfm_interface
    void ymfm_set_timer(uint32_t tnum, int32_t duration_in_clocks) override;

    static uint8_t z80_read(void* user, uint16_t address);
    static void z80_write(void* user, uint16_t address, uint8_t value);
    static uint8_t z80_in(z80*, uint8_t) { return 0xFF; }
    static void z80_out(z80*, uint8_t, uint8_t) {}

    Bus& bus;
    z80 cpu{};
    Opn2 ym;
    Psg psg;
    uint16_t bank = 0;              // 9-bit bank register: Z80 $8000-$FFFF = 68000 (bank << 15)
    bool reset_held = true;
    bool bus_requested = false;
    void update_owners();
    bool fm_effect[6] = {}, psg_effect[4] = {};     // the channel is an effect's (fm_effect: until music next keys it on)
    uint8_t fm_address = 0;         // last YM2612 address written to port 0
    int32_t timer_clocks[2] = {-1, -1};   // YM2612 clocks until each timer expires; -1 = stopped
    double z80_budget = 0;          // Z80 cycles owed to the current sample
    double z80_cycles_per_sample;
    double dc_in[2] = {}, dc_out[2] = {};   // DC-blocking filter state, like the console's output capacitors
    double lp[2] = {};              // Model 1 Low-Pass state
    struct Part { double dc_in = 0, dc_out = 0, lp = 0; } part_filters[kParts];   // `parts`' own filters
    bool part_filters_fresh = true;
    double limit = 1;               // the voices' limiter: the gain that keeps the mix from clipping
};
