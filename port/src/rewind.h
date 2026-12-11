// Rewind's groundwork: every game frame's input (both players) and, at a fixed interval, the
// whole machine (a save state, kept packed in memory). Any frame since the oldest kept state can
// be rebuilt exactly: load the state at or before it, then run the frames between with the
// inputs logged (main.cpp's rewind_rebuild). Time Attack and replay files can sit on the same log.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

namespace rewind_log {

// What the port puts into the machine just before a game frame runs.
struct FrameInput {
    uint8_t p1 = 0;                 // Bus::buttons
    uint8_t coop[9] = {};           // RAM $FFFF30-$FFFF38: Player 2's buttons and co-op's flags
    int8_t jump_stage = -1;         // Bus::jump_stage
    uint8_t airborne = 0;           // Easy Bounce's take-off flags, as set with the input (bit 0 P1, bit 1 P2)
};

class History {
public:
    int interval = 60;              // game frames between kept states (1 s)
    int keep = 60;                  // how many states are kept (the buffer's length / interval)

    void clear();
    bool empty() const { return keys.empty(); }
    // A state is due before `frame` runs (none kept yet, or `interval` frames since the last).
    bool state_due(int frame) const;
    // The state at the start of `frame` (frames run before it). Drops the oldest past `keep`.
    void add_state(int frame, const std::vector<uint8_t>& state);
    // The input of the frame about to run. The frames must follow on from the last state's.
    void add_input(int frame, const FrameInput& input);

    int oldest() const;             // the first frame that can be rebuilt (-1: none)
    int newest() const;             // one past the last frame logged
    // The newest kept state at or before `frame`, unpacked. False: none.
    bool state_at(int frame, int& state_frame, std::vector<uint8_t>& state) const;
    const FrameInput* input(int frame) const;
    // The frame of the newest kept state at or before `frame` (-1: none), and of the next one
    // after `frame` (newest() when there is none).
    int state_frame_at(int frame) const;
    int state_frame_after(int frame) const;
    // Forgets everything from `frame` on (a rewind that plays on from there).
    void truncate(int frame);
    size_t bytes() const;           // memory held

private:
    struct Key {
        int frame;
        std::vector<uint8_t> packed;
    };
    std::deque<Key> keys;
    std::deque<FrameInput> inputs;  // from frame keys.front().frame on
};

// A simple run-length packing (most of a state is runs of one byte: empty RAM, VRAM).
void pack(const std::vector<uint8_t>& in, std::vector<uint8_t>& out);
bool unpack(const std::vector<uint8_t>& in, std::vector<uint8_t>& out);

}  // namespace rewind_log
