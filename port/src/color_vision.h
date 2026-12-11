// Color Vision Deficiency (Video menu): recolours the game's palette so colours that look alike
// to a player with a color vision deficiency look apart. Daltonization: the colour is
// simulated as such a player sees it (Machado, Oliveira and Fernandes 2009, full severity, in
// linear light), and what they would miss (the colour less its simulation) is moved into
// channels they do see (Fidaner, Lin and Ozguven 2005), scaled by the strength. Greys, black
// and white stay as they are.
//
// Applied where the port turns CRAM colours into screen colours (Vdp::color, so both renderers
// and everything drawn from the palette's colours), and to the few colours made from CRAM
// elsewhere (Smooth Water's flows, Smooth Animation's pictures, stage 4's splashes). Off leaves
// every colour as it was. Texture packs' pictures are not recoloured.
#pragma once

#include <cstdint>

namespace color_vision {

enum Mode { Off = 0, Protanopia = 1, Deuteranopia = 2, Tritanopia = 3, kModes };

// The mode and its strength (percent, 0-100). Changes take effect from the next colour made.
void set(int mode, int strength_percent);

// Counts the changes set() made (for pictures built from colours once, to be built again).
unsigned version();

extern bool g_on;               // set() with a mode and a strength above 0
inline bool on() { return g_on; }

// `argb` (0xAARRGGBB) as the mode shows it; alpha kept. Call only when on().
uint32_t apply(uint32_t argb);

// The colour as shown: apply()'s, or `argb` itself when off.
inline uint32_t shown(uint32_t argb) { return g_on ? apply(argb) : argb; }

// The mode's menu name, from its number ("Off" for others).
const char* name(int mode);

// The mode from a command-line word (off, protanopia, deuteranopia, tritanopia, or 0-3); -1: none.
int parse(const char* word);

}  // namespace color_vision
