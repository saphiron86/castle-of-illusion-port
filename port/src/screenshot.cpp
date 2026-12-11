#include "screenshot.h"

#include <SDL3/SDL.h>

#include <atomic>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <thread>

namespace screenshot {

namespace {

std::thread g_writer;
std::atomic<int> g_result{0};                       // 0 nothing new, 1 saved, 2 failed

void write(std::vector<uint8_t> pixels, int width, int height, std::string path)
{
    // Top row first, and opaque (the window's alpha is whatever the last draw left).
    std::vector<uint8_t> rgba(pixels.size());
    const size_t row = (size_t)width * 4;
    for (int y = 0; y < height; y++) {
        const uint8_t* in = &pixels[(size_t)(height - 1 - y) * row];
        uint8_t* out = &rgba[(size_t)y * row];
        for (size_t i = 0; i < row; i += 4)
            out[i] = in[i], out[i + 1] = in[i + 1], out[i + 2] = in[i + 2], out[i + 3] = 255;
    }
    bool ok = false;
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
    if (SDL_Surface* s = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_ABGR8888, rgba.data(), (int)row)) {
        ok = SDL_SavePNG(s, path.c_str());
        SDL_DestroySurface(s);
    }
    if (!ok)
        SDL_Log("Screenshot %s could not be saved: %s", path.c_str(), SDL_GetError());
    g_result = ok ? 1 : 2;
}

}  // namespace

std::string folder()
{
#ifdef __ANDROID__
    if (const char* external = SDL_GetAndroidExternalStoragePath())
        return std::string(external) + "/screenshots";
#endif
    if (const char* test = SDL_getenv("COI_SETTINGS_DIR"); test && *test)   // (settings_folder's test folder)
        return std::string(test) + "/screenshots";
    char* dir = SDL_GetPrefPath("CastleOfIllusion", "Port");   // (settings.cpp's folder)
    if (!dir)
        return "screenshots";
    std::string path = std::string(dir) + "screenshots";
    SDL_free(dir);
    return path;
}

void save(std::vector<uint8_t> rgba_bottom_up, int width, int height, int stage)
{
    if (width <= 0 || height <= 0 || rgba_bottom_up.size() < (size_t)width * height * 4)
        return;
    finish();                                       // (one at a time: a second press waits for the first)
    // coi_2026-12-04_14-03-22_stage05.png; a second in the same second gets _2, _3 ...
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    char name[64];
    std::strftime(name, sizeof(name), "coi_%Y-%m-%d_%H-%M-%S", &local);
    std::string base = folder() + "/" + name;
    if (stage > 0) {
        char tag[16];
        std::snprintf(tag, sizeof(tag), "_stage%02d", stage);
        base += tag;
    }
    std::string path = base + ".png";
    std::error_code error;
    for (int n = 2; std::filesystem::exists(path, error); n++)
        path = base + "_" + std::to_string(n) + ".png";
    g_writer = std::thread(write, std::move(rgba_bottom_up), width, height, std::move(path));
}

const char* result()
{
    switch (g_result.exchange(0)) {
    case 1: return "Screenshot saved";
    case 2: return "The screenshot could not be saved";
    default: return nullptr;
    }
}

void finish()
{
    if (g_writer.joinable())
        g_writer.join();
}

}  // namespace screenshot
