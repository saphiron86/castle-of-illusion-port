#include "effect_voices.h"

#include <algorithm>
#include <cmath>

#include "bus.h"
#include "sound.h"
#include "state_io.h"

namespace {

// The driver's Z80 addresses (docs/sound.md).
constexpr uint16_t kMainLoop = 0x006F;          // z80_MainLoop
constexpr uint16_t kResetPlayback = 0x07D5;
constexpr uint16_t kFromStartMusic = 0x0539;    // z80_StartMusic's return address from there
constexpr uint16_t kCmdFD = 0x0CD7;             // z80_Cmd_FD: loop until released
constexpr uint16_t kLoopRelease = 0x1C08, kPendingSound = 0x1C09, kSfxRequest = 0x1C0A;
constexpr uint16_t kMusicRequest = 0x1C0C, kPauseState = 0x1C12, kPaused = 0x1C13;
constexpr uint16_t kEffectTracks = 0x1E20;
constexpr int kTrackSize = 0x30, kEffectTrackCount = 8;
constexpr uint16_t kDriverEnd = 0x0EF0, kStateStart = 0x1C00;
// What LoadSoundDriver puts at $1C00: the bank, the tables, the timers, the mailbox.
constexpr uint8_t kSeed[15] = {0x07, 0x00, 0x00, 0x80, 0xB4, 0x00, 0xE6, 0x80, 0, 0, 0, 0, 0, 0x07, 0x80};
constexpr uint32_t kDriverHash = 0x400A14AA;          // FNV-1a of $0000-$0EEF

constexpr uint8_t kPauseEffect = 0xC1;

constexpr int kRate = (int)(Sound::kYmClock / Sound::kYmClocksPerSample);
constexpr double kFadeStep = 1.0 / (0.005 * kRate);     // level change a sample: 5 ms, silent to full
// The end of an effect: the driver releases its last note, which dies away within a fifth of a
// second; after half a second it would be faded out. A note left held (one effect does that, and
// the music then takes the channel) is let go over 50 ms.
constexpr uint32_t kTail = kRate / 2, kQuiet = kRate / 20;
constexpr double kTailReleased = 1.0 / (0.300 * kRate), kTailHeld = 1.0 / (0.050 * kRate);

bool is_effect(uint8_t value) { return value >= 0xA0 && value < 0xD0 && value != kPauseEffect && value != 0xC7; }

}  // namespace

void save_z80(StateWriter& w, const z80& cpu)
{
    w.put<uint64_t>(cpu.cyc);
    for (uint16_t v : {cpu.pc, cpu.sp, cpu.ix, cpu.iy, cpu.mem_ptr})
        w.put(v);
    for (uint8_t v : {cpu.a, cpu.b, cpu.c, cpu.d, cpu.e, cpu.h, cpu.l, cpu.a_, cpu.b_, cpu.c_, cpu.d_, cpu.e_, cpu.h_,
                      cpu.l_, cpu.f_, cpu.i, cpu.r})
        w.put(v);
    for (bool v : {(bool)cpu.sf, (bool)cpu.zf, (bool)cpu.yf, (bool)cpu.hf, (bool)cpu.xf, (bool)cpu.pf, (bool)cpu.nf,
                   (bool)cpu.cf})
        w.put(v);
    w.put(cpu.iff_delay);
    w.put(cpu.interrupt_mode);
    w.put(cpu.int_data);
    for (bool v : {(bool)cpu.iff1, (bool)cpu.iff2, (bool)cpu.halted, (bool)cpu.int_pending, (bool)cpu.nmi_pending})
        w.put(v);
}

void load_z80(StateReader& r, z80& cpu)
{
    cpu.cyc = (unsigned long)r.get<uint64_t>();
    for (uint16_t* v : {&cpu.pc, &cpu.sp, &cpu.ix, &cpu.iy, &cpu.mem_ptr})
        r.get(*v);
    for (uint8_t* v : {&cpu.a, &cpu.b, &cpu.c, &cpu.d, &cpu.e, &cpu.h, &cpu.l, &cpu.a_, &cpu.b_, &cpu.c_, &cpu.d_, &cpu.e_,
                       &cpu.h_, &cpu.l_, &cpu.f_, &cpu.i, &cpu.r})
        r.get(*v);
    cpu.sf = r.get<bool>(), cpu.zf = r.get<bool>(), cpu.yf = r.get<bool>(), cpu.hf = r.get<bool>();
    cpu.xf = r.get<bool>(), cpu.pf = r.get<bool>(), cpu.nf = r.get<bool>(), cpu.cf = r.get<bool>();
    r.get(cpu.iff_delay);
    r.get(cpu.interrupt_mode);
    r.get(cpu.int_data);
    cpu.iff1 = r.get<bool>(), cpu.iff2 = r.get<bool>(), cpu.halted = r.get<bool>();
    cpu.int_pending = r.get<bool>(), cpu.nmi_pending = r.get<bool>();
}

// ---------------------------------------------------------------------------
// One voice
// ---------------------------------------------------------------------------

EffectVoice::EffectVoice(Bus& bus) : bus(bus), ym(*this)
{
    ym.reset();
}

void EffectVoice::hook_z80()
{
    cpu.read_byte = z80_read;
    cpu.write_byte = z80_write;
    cpu.port_in = z80_in;
    cpu.port_out = z80_out;
    cpu.userdata = this;
}

void EffectVoice::boot()
{
    std::copy(bus.z80_ram, bus.z80_ram + kStateStart, ram);
    std::fill(ram + kStateStart, ram + sizeof(ram), 0);
    std::copy(std::begin(kSeed), std::end(kSeed), ram + kStateStart);
    z80_init(&cpu);
    hook_z80();
    ym.reset();
    psg = Psg();
    bank = 0;
    timer_clocks[0] = timer_clocks[1] = -1;
    // The driver waits for three vertical blanks before it starts, and its timers' first periods
    // are long ones. Then it stands just before a timer B tick, which is when it starts a
    // requested effect.
    int ticks = 0;
    for (int i = 0; i < kRate; i++) {
        if (i < 900 && i % 300 == 100)
            z80_gen_int(&cpu, 0xFF);
        const int32_t before = timer_clocks[1];
        step();
        ymfm::ym2612::output_data silence;
        ym.generate(&silence);
        ticks += i > 2000 && timer_clocks[1] > before;
        if (ticks >= 4 && timer_clocks[1] <= 2 * Sound::kYmClocksPerSample)
            break;
    }
    cpu.int_pending = false;
    for (int i = 0; i < Psg::kHistory * 8; i++)             // (sample_clean's filter, filled with silence)
        psg.sample_clean(1.0);
}

void EffectVoice::copy(EffectVoice& ready)
{
    cpu = ready.cpu;
    hook_z80();
    std::vector<uint8_t> chip;
    ymfm::ymfm_saved_state saved(chip, true);
    ready.ym.save_restore(saved);
    ymfm::ymfm_saved_state restored(chip, false);
    ym.save_restore(restored);
    psg = ready.psg;
    bank = ready.bank;
    fm_address = ready.fm_address;
    std::copy(std::begin(ready.timer_clocks), std::end(ready.timer_clocks), timer_clocks);
    std::copy(std::begin(ready.ram), std::end(ready.ram), ram);
}

void EffectVoice::start(uint8_t effect)
{
    id = effect;
    held = ending = in_loop = tail = keyed = false;
    tail_samples = quiet_samples = 0;
    level = tail_level = 1;
    ram[kSfxRequest] = effect;
    ram[kLoopRelease] = bus.z80_ram[kLoopRelease];
    game_state = (uint16_t)(bus.ram[0xF300] << 8 | bus.ram[0xF301]);
}

void EffectVoice::ymfm_set_timer(uint32_t tnum, int32_t duration_in_clocks)
{
    if (tnum < 2)
        timer_clocks[tnum] = duration_in_clocks;
}

void EffectVoice::step()
{
    // As Sound::run does for the main Z80.
    const unsigned long target = cpu.cyc + (unsigned long)(Sound::kYmClocksPerSample * Sound::kZ80Clock / Sound::kYmClock);
    while ((long)(cpu.cyc - target) < 0) {
        if (cpu.pc == kCmdFD)
            in_loop = ram[kLoopRelease] == 0;
        z80_step(&cpu);
    }
    for (int t = 0; t < 2; t++) {
        if (timer_clocks[t] < 0)
            continue;
        timer_clocks[t] -= Sound::kYmClocksPerSample;
        if (timer_clocks[t] <= 0) {
            const int32_t overshoot = timer_clocks[t];
            timer_clocks[t] = -1;
            m_engine->engine_timer_expired(t);
            if (timer_clocks[t] > 0)
                timer_clocks[t] += overshoot;
        }
    }
}

bool EffectVoice::playing() const
{
    if ((ram[kSfxRequest] & 0x80) || ram[kPendingSound] != 0x80)
        return true;
    for (int t = 0; t < kEffectTrackCount; t++)
        if (ram[kEffectTracks + t * kTrackSize] & 0x80)
            return true;
    return false;
}

void EffectVoice::sample(double out[2], double gain, bool ladder, bool clean_psg, double psg_steps, double* both)
{
    if (held && !ending && (ram[kSfxRequest] & 0x80))
        return;                                             // (asked for while paused: starts after it)
    if (held || ending) {
        level = std::max(level - kFadeStep, 0.0);
        if (level == 0.0) {
            if (ending)
                id = 0;
            return;                                         // (held: the voice stands still)
        }
    } else if (level < 1) {
        level = std::min(level + kFadeStep, 1.0);
    }
    step();
    ym.ladder = ladder;
    double fm[2];
    ym.generate_fm3(fm);
    const int32_t square = clean_psg ? psg.sample_clean(psg_steps) : psg.sample(psg_steps);
    if (!tail) {
        tail = !playing();
    } else {
        tail_samples++;
        // (A moment for the driver to finish the command that ended its track.)
        if (keyed && tail_samples > kQuiet / 10)
            tail_level = std::max(tail_level - kTailHeld, 0.0);
        else if (tail_samples > kTail)
            tail_level = std::max(tail_level - kTailReleased, 0.0);
        const bool quiet = std::abs(fm[0]) < 1 && std::abs(fm[1]) < 1 && square == 0;
        quiet_samples = quiet ? quiet_samples + 1 : 0;
    }
    if (both) {
        const bool panned = fm[0] != fm[1];
        *both += ((panned ? 0 : fm[0] * tail_level) + square) * level * gain;
        for (int c = 0; c < 2 && panned; c++)
            out[c] += fm[c] * tail_level * level * gain;
    } else {
        for (int c = 0; c < 2; c++)
            out[c] += (fm[c] * tail_level + square) * level * gain;
    }
    if (tail_level == 0.0 || quiet_samples >= kQuiet)
        id = 0;
}

uint8_t EffectVoice::z80_read(void* user, uint16_t address)
{
    EffectVoice& v = *static_cast<EffectVoice*>(user);
    if (address < 0x4000)
        return v.ram[address & 0x1FFF];
    if (address < 0x6000)
        return v.ym.read(address & 3);
    if (address < 0x8000)
        return 0xFF;
    return v.bus.read8((uint32_t)v.bank << 15 | (address & 0x7FFF));
}

void EffectVoice::z80_write(void* user, uint16_t address, uint8_t value)
{
    EffectVoice& v = *static_cast<EffectVoice*>(user);
    if (address < 0x4000) {
        const uint16_t a = address & 0x1FFF;
        v.ram[a] = value;
        if (a == kLoopRelease && value == 0 && v.id)
            v.bus.z80_ram[a] = 0;                           // (a loop took the release, as the main driver's would)
    } else if (address < 0x6000) {
        v.ym.write(address & 3, value);
        if ((address & 3) == 0)
            v.fm_address = value;
        else if ((address & 3) == 1 && v.fm_address == 0x28 && (value & 7) == 2)
            v.keyed = value & 0xF0;                         // FM 3's key
    } else if (address < 0x6100) {
        v.bank = ((v.bank >> 1) | ((value & 1) << 8)) & 0x1FF;
    } else if (address == 0x7F11) {
        v.psg.write(value);
    }
}

void EffectVoice::save_state(StateWriter& w)
{
    w.put(id);
    w.put(held);
    w.put(ending);
    w.put(in_loop);
    w.put(tail);
    w.put(game_state);
    w.put(keyed);
    w.put(fm_address);
    w.put(tail_samples);
    w.put(quiet_samples);
    w.put(level);
    w.put(tail_level);
    save_z80(w, cpu);
    std::vector<uint8_t> chip;
    ymfm::ymfm_saved_state saved(chip, true);
    ym.save_restore(saved);
    w.put<uint32_t>((uint32_t)chip.size());
    w.bytes(chip.data(), chip.size());
    psg.save_state(w);
    w.put(bank);
    w.put_array(timer_clocks);
    w.bytes(ram + kStateStart, sizeof(ram) - kStateStart);  // (the driver itself is the main Z80's)
}

bool EffectVoice::load_state(StateReader& r)
{
    r.get(id);
    r.get(held);
    r.get(ending);
    r.get(in_loop);
    r.get(tail);
    r.get(game_state);
    r.get(keyed);
    r.get(fm_address);
    r.get(tail_samples);
    r.get(quiet_samples);
    r.get(level);
    r.get(tail_level);
    hook_z80();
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
    r.get_array(timer_clocks);
    std::copy(bus.z80_ram, bus.z80_ram + kStateStart, ram);
    r.bytes(ram + kStateStart, sizeof(ram) - kStateStart);
    return r.ok();
}

// ---------------------------------------------------------------------------
// The voices
// ---------------------------------------------------------------------------

bool EffectVoices::known_driver() const
{
    uint32_t h = 0x811C9DC5u;
    for (int a = 0; a < kDriverEnd; a++)
        h = (h ^ bus.z80_ram[a]) * 0x01000193u;
    return h == kDriverHash;
}

void EffectVoices::driver_started()
{
    clear();
    booted.reset();
}

bool EffectVoices::ready()
{
    if (!booted) {
        if (!known_driver())
            return false;
        booted = std::make_unique<EffectVoice>(bus);
        booted->boot();
    }
    return true;
}

void EffectVoices::clear()
{
    for (auto& v : voices)
        v->id = 0;
    busy = 0;
}

void EffectVoices::play_chime(uint8_t effect)
{
    if (!ready())
        return;
    EffectVoice& v = free_voice();
    v.copy(*booted);
    v.start(effect);
    v.chime = true;
    busy = 0;
    for (auto& o : voices)
        busy += o->id != 0;
}

// Never out of voices: an effect playing again restarts (its old voice fades out), so the game's
// 40 effects and the fading ones are the most there can be.
EffectVoice& EffectVoices::free_voice()
{
    for (auto& v : voices)
        if (!v->id)
            return *v;
    voices.push_back(std::make_unique<EffectVoice>(bus));
    return *voices.back();
}

bool EffectVoices::mailbox_write(uint16_t address, uint8_t value)
{
    if (address == kLoopRelease) {
        for (auto& v : voices)
            if (v->id)
                v->ram[kLoopRelease] = value;
        return false;
    }
    if (address != kSfxRequest || !enabled || !is_effect(value) || !ready())
        return false;
    for (auto& v : voices)
        if (v->id == value && !v->chime)
            v->ending = true;
    EffectVoice& v = free_voice();
    v.copy(*booted);
    v.start(value);
    v.chime = false;
    started++;
    busy = 0;
    for (auto& o : voices)
        busy += o->id != 0;
    peak = std::max(peak, busy);
    return true;
}

void EffectVoices::stop_all()
{
    for (auto& v : voices)
        v->ending |= !v->chime;
}

void EffectVoices::stop_loops()
{
    for (auto& v : voices)
        if (v->id && v->looping() && !v->ending && !v->chime) {
            v->ending = true;
            ended_loops++;
        }
}

void EffectVoices::watch(const z80& main)
{
    if (main.pc != kResetPlayback)
        return;
    const uint16_t back = bus.z80_ram[main.sp & 0x1FFF] | bus.z80_ram[(main.sp + 1) & 0x1FFF] << 8;
    if (back == kFromStartMusic)
        stop_loops();
    else
        stop_all();
}

void EffectVoices::sample(double out[2], double gain, bool ladder, bool clean_psg, double psg_steps, double* both)
{
    const uint8_t pause = bus.z80_ram[kPauseState];
    const bool paused = bus.z80_ram[kPaused] || pause == 1 || pause == 2;
    const uint16_t state = (uint16_t)(bus.ram[0xF300] << 8 | bus.ram[0xF301]);
    busy = 0;
    for (auto& v : voices) {
        if (!v->id)
            continue;
        v->held = paused && !v->chime;
        if (v->looping() && v->game_state != state && !v->chime)
            v->ending = true;                               // left the level with the loop never released
        v->sample(out, gain, ladder, clean_psg, psg_steps, both);
        busy += v->id != 0;
    }
}

void EffectVoices::save_state(StateWriter& w)
{
    w.put<uint32_t>((uint32_t)std::count_if(voices.begin(), voices.end(), [](const auto& v) { return v->id != 0 && !v->chime; }));
    for (auto& v : voices)
        if (v->id && !v->chime)
            v->save_state(w);
}

bool EffectVoices::load_state(StateReader& r)
{
    for (auto& v : voices)                              // (a chime plays on)
        if (!v->chime)
            v->id = 0;
    const uint32_t n = r.get<uint32_t>();
    if (!r.ok() || n > 1000)
        return false;
    for (uint32_t i = 0; i < n; i++) {
        EffectVoice& v = free_voice();
        if (!v.load_state(r)) {
            clear();
            return false;
        }
        v.chime = false;
    }
    busy = 0;
    for (auto& o : voices)
        busy += o->id != 0;
    return true;
}
