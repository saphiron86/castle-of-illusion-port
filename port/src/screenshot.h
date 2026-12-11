// Screenshots (F12, or a controller's Share button; both remappable): the window's picture as
// it is shown (widescreen, filters, shaders, an art pack), before the menu and its notices are
// drawn over it, saved as a PNG in the screenshots folder. The file is written on a thread of
// its own, so the game doesn't wait for it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace screenshot {

// The folder: beside settings.ini on a PC; on Android the app's folder on shared storage
// (Android/data/<app>/files/screenshots), which a file manager or a computer can reach.
std::string folder();

// Saves a picture read from the window: RGBA, bottom row first (as glReadPixels gives it).
// `stage` (1-28, 0: none) goes in the file's name.
void save(std::vector<uint8_t> rgba_bottom_up, int width, int height, int stage);

// What became of the last one, once (nullptr: nothing new): "Screenshot saved" or why not.
const char* result();

// Waits for a file still being written (before the program ends).
void finish();

}  // namespace screenshot
