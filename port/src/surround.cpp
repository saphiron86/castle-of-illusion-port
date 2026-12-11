#include "surround.h"

#include <algorithm>
#include <cmath>

namespace {

// The music: the front speakers as in stereo, the surrounds a little lower and later (so it
// still comes from the front), and a little of its bass in the LFE.
constexpr float kSurround = 0.6f;               // 5.1's surrounds, 7.1's sides: -4.4 dB
constexpr float kBack = 0.5f;                   // 7.1's backs: -6 dB
constexpr float kSurroundDelay = 0.012f;        // seconds (5.1)
constexpr float kSideDelay = 0.010f, kBackDelay = 0.015f;   // (7.1)
constexpr float kMusicLfe = 0.15f;              // (receivers play the LFE 10 dB louder)
// The effects: three quarters of their power from the centre speaker, the rest from the front
// ones, the power together as in stereo. Those panned to a side: that front speaker, as in stereo.
constexpr float kCentre = 1.2247f;              // sqrt(0.75 * 2)
constexpr float kFront = 0.5f;                  // sqrt(0.25)
// With the speakers around them the effects sound louder than in stereo: turned down a little.
constexpr float kEffects = 0.78f;
// The thunder: every speaker, and the LFE.
constexpr float kThunder = 0.7f, kThunderLfe = 0.9f;

constexpr float kCeiling = 32000, kRelease = 0.150f;

}  // namespace

void Surround::Biquad::low_pass(double hz, double q, int rate)
{
    const double w = 2 * 3.14159265358979 * hz / rate, alpha = std::sin(w) / (2 * q), c = std::cos(w);
    *this = Biquad();
    b1 = (1 - c) / (1 + alpha);
    b0 = b2 = b1 / 2;
    a1 = -2 * c / (1 + alpha);
    a2 = (1 - alpha) / (1 + alpha);
}

double Surround::Biquad::run(double x)
{
    const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1, x1 = x;
    y2 = y1, y1 = y;
    return y;
}

Surround::Surround(int rate) : rate(rate) {}

void Surround::set(int channels, int lfe_hz)
{
    if (channels == count && lfe_hz == lfe)
        return;
    count = channels;
    lfe = lfe_hz;
    clear();
}

void Surround::clear()
{
    delayed.assign((size_t)(rate * kBackDelay + 2) * 2, 0.0f);
    at = 0;
    low[0].low_pass(lfe, 0.5412, rate);             // (a fourth-order Butterworth's two halves)
    low[1].low_pass(lfe, 1.3066, rate);
    limit = 1;
}

void Surround::mix(const float* parts, const float* thunder, size_t frames, std::vector<int16_t>& out)
{
    const size_t ring = delayed.size() / 2;
    auto delay = [&](float seconds) { return (at + ring - (size_t)(seconds * rate)) % ring * 2; };
    const float recover = 1 - std::exp(-1 / (kRelease * rate));
    for (size_t i = 0; i < frames; i++, parts += kParts) {
        delayed[at * 2] = parts[0];
        delayed[at * 2 + 1] = parts[1];
        const float t[2] = {thunder ? thunder[i * 2] : 0, thunder ? thunder[i * 2 + 1] : 0};
        float v[8];
        for (int side = 0; side < 2; side++) {
            v[side] = parts[side] + kEffects * (parts[2 + side] + kFront * parts[4]) + kThunder * t[side];
            if (count == 8) {
                v[4 + side] = kBack * delayed[delay(kBackDelay) + side] + kThunder * t[side];
                v[6 + side] = kSurround * delayed[delay(kSideDelay) + side] + kThunder * t[side];
            } else {
                v[4 + side] = kSurround * delayed[delay(kSurroundDelay) + side] + kThunder * t[side];
            }
        }
        v[2] = kEffects * kCentre * parts[4] + kThunder * (t[0] + t[1]) / 2;
        const double bass = kMusicLfe * (parts[0] + parts[1]) / 2 + kThunderLfe * (t[0] + t[1]) / 2;
        v[3] = (float)low[1].run(low[0].run(bass));
        at = (at + 1) % ring;

        // All the speakers dip together if one would clip, and come back over 150 ms.
        limit += (1 - limit) * recover;
        float peak = 0;
        for (int c = 0; c < count; c++)
            peak = std::max(peak, std::fabs(v[c]));
        if (peak * limit > kCeiling)
            limit = kCeiling / peak;
        lowest_limit = std::min(lowest_limit, limit);
        for (int c = 0; c < count; c++)
            out.push_back((int16_t)std::clamp((int)(v[c] * limit), -32768, 32767));
    }
}
