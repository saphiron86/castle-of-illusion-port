// Surround (Enhancements > Audio): the game's music, its effects and stage 4's thunder, mixed for
// 5.1 and 7.1 speakers. See docs/sound.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

class Surround {
public:
    static constexpr int kParts = 5;

    explicit Surround(int rate);

    // 6 channels (FL FR C LFE and the two surrounds) or 8 (FL FR C LFE BL BR SL SR), SDL's order.
    // Changing anything starts the delays and filters afresh.
    void set(int channels, int lfe_hz);
    int channels() const { return count; }
    void clear();

    // Each frame of `parts` is music L, R, effects panned L, R and effects on both; `thunder` is stereo (nullptr: none).
    // All in 16-bit units. Appends to `out`.
    void mix(const float* parts, const float* thunder, size_t frames, std::vector<int16_t>& out);

    float lowest_limit = 1;             // statistics: the furthest the limiter went down

private:
    struct Biquad {
        double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        void low_pass(double hz, double q, int rate);
        double run(double x);
    };

    int rate, count = 0, lfe = 0;
    std::vector<float> delayed;         // the music's last samples (stereo), a ring
    size_t at = 0;
    Biquad low[2];                      // the LFE's low-pass, 24 dB an octave
    float limit = 1;
};
