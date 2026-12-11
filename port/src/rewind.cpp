#include "rewind.h"

namespace rewind_log {

void History::clear()
{
    keys.clear();
    inputs.clear();
}

bool History::state_due(int frame) const
{
    return keys.empty() || frame - keys.back().frame >= interval;
}

void History::add_state(int frame, const std::vector<uint8_t>& state)
{
    if (!keys.empty() && frame != newest())
        clear();                                    // (not where the log left off: start again)
    Key k{frame, {}};
    pack(state, k.packed);
    keys.push_back(std::move(k));
    while ((int)keys.size() > keep) {
        const int dropped = keys[1].frame - keys[0].frame;
        keys.pop_front();
        inputs.erase(inputs.begin(), inputs.begin() + std::min<size_t>(dropped, inputs.size()));
    }
}

void History::add_input(int frame, const FrameInput& input)
{
    if (keys.empty())
        return;
    if (frame != newest()) {                        // (a gap: nothing to rebuild from)
        clear();
        return;
    }
    inputs.push_back(input);
}

int History::oldest() const
{
    return keys.empty() ? -1 : keys.front().frame;
}

int History::newest() const
{
    return keys.empty() ? -1 : keys.front().frame + (int)inputs.size();
}

bool History::state_at(int frame, int& state_frame, std::vector<uint8_t>& state) const
{
    for (auto k = keys.rbegin(); k != keys.rend(); ++k)
        if (k->frame <= frame) {
            state_frame = k->frame;
            return unpack(k->packed, state);
        }
    return false;
}

int History::state_frame_at(int frame) const
{
    for (auto k = keys.rbegin(); k != keys.rend(); ++k)
        if (k->frame <= frame)
            return k->frame;
    return -1;
}

int History::state_frame_after(int frame) const
{
    for (const Key& k : keys)
        if (k.frame > frame)
            return k.frame;
    return newest();
}

const FrameInput* History::input(int frame) const
{
    if (keys.empty() || frame < keys.front().frame || frame >= newest())
        return nullptr;
    return &inputs[frame - keys.front().frame];
}

void History::truncate(int frame)
{
    while (!keys.empty() && keys.back().frame > frame)
        keys.pop_back();
    if (keys.empty()) {
        inputs.clear();
        return;
    }
    const int keep_inputs = frame - keys.front().frame;
    if (keep_inputs >= 0 && keep_inputs < (int)inputs.size())
        inputs.resize(keep_inputs);
}

size_t History::bytes() const
{
    size_t n = inputs.size() * sizeof(FrameInput);
    for (const Key& k : keys)
        n += k.packed.capacity();
    return n;
}

// Tokens: a byte n < 128, then n + 1 bytes as they are; a byte n >= 128, then one byte that
// repeats n - 128 + 3 times.
void pack(const std::vector<uint8_t>& in, std::vector<uint8_t>& out)
{
    out.clear();
    out.reserve(in.size() / 4 + 16);
    const size_t n = in.size();
    size_t i = 0, literal = 0;                      // literal: where the bytes as they are start
    auto flush = [&](size_t end) {
        while (literal < end) {
            const size_t count = std::min<size_t>(end - literal, 128);
            out.push_back((uint8_t)(count - 1));
            out.insert(out.end(), in.begin() + literal, in.begin() + literal + count);
            literal += count;
        }
    };
    while (i < n) {
        size_t run = 1;
        while (i + run < n && run < 130 && in[i + run] == in[i])
            run++;
        if (run >= 3) {
            flush(i);
            out.push_back((uint8_t)(128 + run - 3));
            out.push_back(in[i]);
            i += run;
            literal = i;
        } else {
            i += run;
        }
    }
    flush(n);
    out.shrink_to_fit();
}

bool unpack(const std::vector<uint8_t>& in, std::vector<uint8_t>& out)
{
    out.clear();
    size_t i = 0;
    while (i < in.size()) {
        const uint8_t t = in[i++];
        if (t < 128) {
            const size_t count = t + 1;
            if (i + count > in.size())
                return false;
            out.insert(out.end(), in.begin() + i, in.begin() + i + count);
            i += count;
        } else {
            if (i >= in.size())
                return false;
            out.insert(out.end(), (size_t)(t - 128 + 3), in[i++]);
        }
    }
    return true;
}

}  // namespace rewind_log
