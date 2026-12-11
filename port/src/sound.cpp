#include "sound.h"

#include <algorithm>
#include <cmath>

#include "bus.h"
#include "state_io.h"

// ---------------------------------------------------------------------------
// Z80, YM2612 and mixing
// ---------------------------------------------------------------------------

Sound::Sound(Bus& bus) : voices(bus), bus(bus), ym(*this)
{
    z80_cycles_per_sample = kYmClocksPerSample * kZ80Clock / kYmClock;
    ym.reset();
    set_reset(true);
}

void Sound::power_on()
{
    set_reset(true);
    ym.reset();
    psg = Psg();
    bank = 0;
    bus_requested = false;
    timer_clocks[0] = timer_clocks[1] = -1;
    z80_budget = 0;
    dc_in[0] = dc_in[1] = dc_out[0] = dc_out[1] = 0;
    lp[0] = lp[1] = 0;
    part_filters_fresh = true;
    limit = 1;
    voices.driver_started();
}

void Sound::save_state(StateWriter& w)
{
    save_z80(w, cpu);
    std::vector<uint8_t> chip;
    ymfm::ymfm_saved_state saved(chip, true);
    ym.save_restore(saved);
    w.put<uint32_t>((uint32_t)chip.size());
    w.bytes(chip.data(), chip.size());
    psg.save_state(w);
    w.put(bank);
    w.put(reset_held);
    w.put(bus_requested);
    w.put_array(timer_clocks);
    w.put(z80_budget);
    w.put_array(dc_in);
    w.put_array(dc_out);
    w.put_array(lp);
    if (voices.any() || limit != 1) {               // (else nothing: as states were before the voices)
        w.put(limit);
        voices.save_state(w);
    }
}

bool Sound::load_state(StateReader& r)
{
    // (In a game that never released the Z80 from reset, it has no memory to run on yet.)
    cpu.read_byte = z80_read;
    cpu.write_byte = z80_write;
    cpu.port_in = z80_in;
    cpu.port_out = z80_out;
    cpu.userdata = this;
    load_z80(r, cpu);
    const uint32_t size = r.get<uint32_t>();
    if (!r.ok() || size > r.left())
        return false;
    std::vector<uint8_t> chip(size);
    r.bytes(chip.data(), size);
    ymfm::ymfm_saved_state saved(chip, false);
    ym.save_restore(saved);
    psg.load_state(r);
    r.get(bank);
    r.get(reset_held);
    r.get(bus_requested);
    r.get_array(timer_clocks);
    r.get(z80_budget);
    r.get_array(dc_in);
    r.get_array(dc_out);
    r.get_array(lp);
    limit = 1;
    voices.driver_started();
    if (r.left()) {
        r.get(limit);
        return voices.load_state(r) && r.ok();
    }
    return r.ok();
}

void Opn2::generate_sample(output_data* out)
{
    if (ladder) {
        generate(out);
        return;
    }
    // As ymfm::ym3438::generate: the channels summed with no DAC discontinuity.
    m_fm.clock(fm_engine::ALL_CHANNELS);
    if (!m_dac_enable) {
        m_fm.output(out->clear(), 5, 256, fm_engine::ALL_CHANNELS);
    } else {
        int32_t dacval = int16_t(m_dac_data << 7) >> 7;
        out->data[0] = m_fm.regs().ch_output_0(0x102) ? dacval : 0;
        out->data[1] = m_fm.regs().ch_output_1(0x102) ? dacval : 0;
        m_fm.output(*out, 5, 256, fm_engine::ALL_CHANNELS ^ (1 << 5));
    }
    out->data[0] = (out->data[0] * 128) / 6;
    out->data[1] = (out->data[1] * 128) / 6;
}

void Opn2::generate_sample(double out[2], const double gain[6])
{
    // As generate (with the ladder effect) or generate_sample (without), channel by channel.
    m_fm.clock(fm_engine::ALL_CHANNELS);
    out[0] = out[1] = 0;
    for (int channel = 0; channel < 6; channel++) {
        output_data sample;
        sample.clear();
        if (channel == 5 && m_dac_enable) {
            const int32_t dacval = int16_t(m_dac_data << 7) >> 7;
            sample.data[0] = m_fm.regs().ch_output_0(0x102) ? dacval : 0;
            sample.data[1] = m_fm.regs().ch_output_1(0x102) ? dacval : 0;
        } else {
            m_fm.output(sample, 5, 256, 1 << channel);
        }
        for (int c = 0; c < 2; c++)
            out[c] += gain[channel] * (ladder ? dac_discontinuity(sample.data[c]) : sample.data[c]);
    }
    const double scale = ladder ? 128.0 * 64 / (6 * 65) : 128.0 / 6;
    out[0] *= scale;
    out[1] *= scale;
}

void Opn2::generate_split(double music[2], double effects[3], const bool effect[6])
{
    m_fm.clock(fm_engine::ALL_CHANNELS);
    music[0] = music[1] = effects[0] = effects[1] = effects[2] = 0;
    const double silent = ladder ? dac_discontinuity(0) : 0;
    for (int channel = 0; channel < 6; channel++) {
        output_data sample;
        sample.clear();
        if (channel == 5 && m_dac_enable) {
            const int32_t dacval = int16_t(m_dac_data << 7) >> 7;
            sample.data[0] = m_fm.regs().ch_output_0(0x102) ? dacval : 0;
            sample.data[1] = m_fm.regs().ch_output_1(0x102) ? dacval : 0;
        } else {
            m_fm.output(sample, 5, 256, 1 << channel);
        }
        const bool panned = sample.data[0] != sample.data[1];
        for (int c = 0; c < 2; c++) {
            const double v = ladder ? dac_discontinuity(sample.data[c]) : sample.data[c];
            if (!effect[channel]) {
                music[c] += v;
                continue;
            }
            music[c] += silent;
            if (panned)
                effects[c] += v - silent;
            else if (c == 0)
                effects[2] += v - silent;
        }
    }
    const double scale = ladder ? 128.0 * 64 / (6 * 65) : 128.0 / 6;
    for (int c = 0; c < 2; c++)
        music[c] *= scale;
    for (int c = 0; c < 3; c++)
        effects[c] *= scale;
}

void Opn2::generate_fm3(double out[2])
{
    m_fm.clock(1 << 2);
    output_data sample;
    m_fm.output(sample.clear(), 5, 256, 1 << 2);
    for (int c = 0; c < 2; c++)
        out[c] = ladder ? (dac_discontinuity(sample.data[c]) - dac_discontinuity(0)) * (128.0 * 64 / (6 * 65))
                        : sample.data[c] * (128.0 / 6);
}

// Which channels the driver's effects play on: its effect tracks (Z80 $1E20, 8 of $30 bytes:
// two for the $C7-$CF effects, then FM 3-6 and PSG 1-3) are playing while bit 7 of their first
// byte is set; the second is the channel ($02, $04-$06: FM 3-6; $80, $A0, $C0: PSG). PSG 3's
// noise goes with it. An FM channel stays the effect's after its track ends, while the last
// note dies away, until the music keys a note on there.
void Sound::update_owners()
{
    bool fm[6] = {};
    std::fill(psg_effect, psg_effect + 4, false);
    for (int t = 0; t < 8; t++) {
        const uint8_t* track = bus.z80_ram + 0x1E20 + t * 0x30;
        if (!(track[0] & 0x80))
            continue;
        const uint8_t channel = track[1];
        if (channel & 0x80) {
            const int n = (channel >> 5) & 3;
            psg_effect[n] = true;
            if (n == 2)
                psg_effect[3] = true;
        } else if (channel <= 2) {
            fm[channel] = true;
        } else if (channel >= 4 && channel <= 6) {
            fm[channel - 1] = true;
        }
    }
    for (int c = 0; c < 6; c++)
        fm_effect[c] |= fm[c];
}

void Sound::set_reset(bool held)
{
    if (held && !reset_held) {
        voices.clear();
    } else if (!held && reset_held) {
        z80_init(&cpu);
        cpu.read_byte = z80_read;
        cpu.write_byte = z80_write;
        cpu.port_in = z80_in;
        cpu.port_out = z80_out;
        cpu.userdata = this;
        ym.reset();                                 // the Z80 reset line also resets the YM2612
        timer_clocks[0] = timer_clocks[1] = -1;
    }
    if (!held && reset_held)
        voices.driver_started();
    reset_held = held;
}

void Sound::ymfm_set_timer(uint32_t tnum, int32_t duration_in_clocks)
{
    if (tnum < 2)
        timer_clocks[tnum] = duration_in_clocks;
}

void Sound::run(double z80_cycles, std::vector<int16_t>& out)
{
    const double psg_steps_per_sample = (kZ80Clock / 16.0) / sample_rate();
    z80_budget += z80_cycles;
    while (z80_budget >= z80_cycles_per_sample) {
        z80_budget -= z80_cycles_per_sample;

        // Run the Z80 for one sample's worth of cycles, unless it is held.
        if (!reset_held && !bus_requested) {
            // cyc is 32 bits on Windows and wraps after about 20 minutes, so compare the
            // difference rather than the values, or the Z80 stops for good at the wrap.
            unsigned long target = cpu.cyc + (unsigned long)z80_cycles_per_sample;
            if (voices.any()) {
                while ((long)(cpu.cyc - target) < 0) {
                    voices.watch(cpu);
                    z80_step(&cpu);
                }
            } else {
                while ((long)(cpu.cyc - target) < 0)
                    z80_step(&cpu);
            }
        }

        // Advance the YM2612 timers by one sample (144 clocks).
        for (int t = 0; t < 2; t++) {
            if (timer_clocks[t] < 0)
                continue;
            timer_clocks[t] -= kYmClocksPerSample;
            if (timer_clocks[t] <= 0) {
                int32_t overshoot = timer_clocks[t];
                timer_clocks[t] = -1;
                timer_expirations[t]++;
                m_engine->engine_timer_expired(t);  // sets the status flag and re-arms via ymfm_set_timer
                if (timer_clocks[t] > 0)
                    timer_clocks[t] += overshoot;
            }
        }

        ym.ladder = !clear_fm;
        double chips[2];                            // both chips together
        double part[kParts];
        if (apart) {
            update_owners();
            ym.generate_split(part, part + 2, fm_effect);
            double music, effects;
            psg.sample_split(psg_steps_per_sample, psg_effect, clean_psg, music, effects);
            part[4] += effects;
            for (int c = 0; c < 2; c++)
                part[c] = (part[c] + music) * music_gain;
            for (int c = 2; c < kParts; c++)
                part[c] *= effects_gain;
            if (voices.any())
                voices.sample(part + 2, effects_gain, !clear_fm, clean_psg, psg_steps_per_sample, &part[4]);
            for (int c = 0; c < 2; c++)
                chips[c] = part[c] + part[2 + c] + part[4];
        } else if (music_gain == 1.0f && effects_gain == 1.0f) {
            ymfm::ym2612::output_data ym_out;
            ym.generate_sample(&ym_out);
            const int32_t psg_out = clean_psg ? psg.sample_clean(psg_steps_per_sample) : psg.sample(psg_steps_per_sample);
            for (int c = 0; c < 2; c++)
                chips[c] = ym_out.data[c] + psg_out;
        } else {
            update_owners();
            double fm[6];
            float square[4];
            for (int c = 0; c < 6; c++)
                fm[c] = fm_effect[c] ? effects_gain : music_gain;
            for (int c = 0; c < 4; c++)
                square[c] = psg_effect[c] ? effects_gain : music_gain;
            ym.generate_sample(chips, fm);
            const double psg_out = psg.sample_gains(psg_steps_per_sample, square, clean_psg);
            chips[0] += psg_out;
            chips[1] += psg_out;
        }
        const bool with_voices = voices.any();
        if (with_voices && !apart)
            voices.sample(chips, effects_gain, !clear_fm, clean_psg, psg_steps_per_sample);
        // Model 1 Low-Pass: first order at 3390 Hz (BlastEm's default for a Model 1).
        static const double kLowPass = 1.0 - std::exp(-2.0 * 3.14159265358979 * 3390.0 / (kYmClock / kYmClocksPerSample));
        for (int c = 0; c < 2; c++) {
            // First-order high-pass (about 5 Hz) removes the constant offset of the chips' outputs.
            double in = chips[c];
            dc_out[c] = in - dc_in[c] + 0.9994 * dc_out[c];
            dc_in[c] = in;
            lp[c] += kLowPass * (dc_out[c] - lp[c]);
            chips[c] = low_pass ? lp[c] : dc_out[c];
        }
        if (apart) {
            for (int p = 0; p < kParts; p++) {      // the same filters for each
                Part& f = part_filters[p];
                if (part_filters_fresh)
                    f = {part[p], 0, 0};
                f.dc_out = part[p] - f.dc_in + 0.9994 * f.dc_out;
                f.dc_in = part[p];
                f.lp += kLowPass * (f.dc_out - f.lp);
                parts.push_back((float)(low_pass ? f.lp : f.dc_out));
            }
            part_filters_fresh = false;
        } else {
            part_filters_fresh = true;
        }
        // Many voices together could clip: then the whole mix dips, and comes back over 150 ms.
        if (with_voices || limit != 1) {
            constexpr double kCeiling = 32000;
            static const double kRelease = 1.0 - std::exp(-1.0 / (0.150 * kYmClock / kYmClocksPerSample));
            limit += (1.0 - limit) * kRelease;
            if (limit > 0.9999)
                limit = 1;
            const double peak = std::max(std::abs(chips[0]), std::abs(chips[1]));
            if (peak * limit > kCeiling)
                limit = kCeiling / peak;
            lowest_limit = std::min(lowest_limit, limit);
        }
        for (int c = 0; c < 2; c++)
            out.push_back((int16_t)std::clamp((int)(chips[c] * limit), -32768, 32767));
    }
}

uint8_t Sound::z80_read(void* user, uint16_t address)
{
    Sound& s = *static_cast<Sound*>(user);
    if (address < 0x4000)
        return s.bus.z80_ram[address & 0x1FFF];
    if (address < 0x6000)
        return s.ym.read(address & 3);
    if (address < 0x8000)
        return 0xFF;
    return s.bus.read8((uint32_t)s.bank << 15 | (address & 0x7FFF));
}

void Sound::z80_write(void* user, uint16_t address, uint8_t value)
{
    Sound& s = *static_cast<Sound*>(user);
    if (address < 0x4000)
        s.bus.z80_ram[address & 0x1FFF] = value;
    else if (address < 0x6000) {
        s.ym.write(address & 3, value);
        if ((address & 3) == 0)
            s.fm_address = value;
        else if ((address & 3) == 1 && s.fm_address == 0x28 && (value & 0xF0) && (value & 3) != 3) {
            // A key on: the channel is the music's again unless an effect is still playing there.
            s.fm_effect[(value & 3) + (value & 4 ? 3 : 0)] = false;
            s.update_owners();
        }
    }
    else if (address < 0x6100)
        s.bank = ((s.bank >> 1) | ((value & 1) << 8)) & 0x1FF;   // one bit per write, LSB first
    else if (address == 0x7F11)
        s.psg.write(value);
    else if (address >= 0x8000)
        s.bus.write8((uint32_t)s.bank << 15 | (address & 0x7FFF), value);
}
