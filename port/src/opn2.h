// The YM2612 (used by sound.cpp and effect_voices.cpp).
#pragma once

#include "ymfm_opn.h"

// The YM2612, with its DAC's "ladder effect" (the crossover distortion of the first
// consoles' discrete YM2612) optional: off, it sounds as the YM3438 in later consoles does.
class Opn2 : public ymfm::ym2612 {
public:
    using ymfm::ym2612::ym2612;
    bool ladder = true;
    void generate_sample(output_data* out);
    // The same chip state with each channel (FM 1-6, 6 also the DAC) at its own gain.
    void generate_sample(double out[2], const double gain[6]);
    // The same with the music's channels (each side's constant offset with them) and the effects'
    // apart (Surround): the effects panned to a side, left and right, and those on both.
    void generate_split(double music[2], double effects[3], const bool effect[6]);
    // Only FM 3, the channel the game's effects use, without the silent channel's constant offset.
    void generate_fm3(double out[2]);
};
