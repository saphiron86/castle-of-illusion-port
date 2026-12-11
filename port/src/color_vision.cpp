#include "color_vision.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <string>

namespace color_vision {

bool g_on = false;

namespace {

int g_mode = Off, g_strength = -1;
unsigned g_version = 0;
float g_matrix[9];                  // linear RGB in -> linear RGB out
float g_decode[256];                // sRGB byte -> linear
constexpr int kEncode = 65536;
uint8_t g_encode[kEncode];          // linear (0 to kEncode - 1) -> sRGB byte
bool g_tables = false;

double to_linear(double v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); }
double to_srgb(double v) { return v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1.0 / 2.4) - 0.055; }

void build_tables()
{
    for (int i = 0; i < 256; i++)
        g_decode[i] = (float)to_linear(i / 255.0);
    for (int i = 0; i < kEncode; i++)
        g_encode[i] = (uint8_t)std::lround(std::clamp(to_srgb(i / (double)(kEncode - 1)), 0.0, 1.0) * 255.0);
    g_tables = true;
}

// How each deficiency sees linear RGB (Machado et al. 2009, severity 1.0).
constexpr double kSimulate[kModes][9] = {
    {1, 0, 0, 0, 1, 0, 0, 0, 1},
    {0.152286, 1.052583, -0.204868, 0.114503, 0.786281, 0.099216, -0.003882, -0.048116, 1.051998},
    {0.367322, 0.860646, -0.227968, 0.280085, 0.672501, 0.047413, -0.011820, 0.042940, 0.968881},
    {1.255528, -0.076749, -0.178779, -0.078411, 0.930809, 0.147602, 0.004733, 0.691367, 0.303900},
};

// Where the unseen part goes (Fidaner et al. 2005): red's into green and blue for the red-green
// deficiencies, blue's into red and green for tritanopia.
constexpr double kShift[kModes][9] = {
    {0, 0, 0, 0, 0, 0, 0, 0, 0},
    {0, 0, 0, 0.7, 1, 0, 0.7, 0, 1},
    {0, 0, 0, 0.7, 1, 0, 0.7, 0, 1},
    {1, 0, 0.7, 0, 1, 0.7, 0, 0, 0},
};

}  // namespace

void set(int mode, int strength_percent)
{
    if (mode < 0 || mode >= kModes)
        mode = Off;
    strength_percent = std::clamp(strength_percent, 0, 100);
    if (mode == g_mode && strength_percent == g_strength)
        return;
    g_mode = mode, g_strength = strength_percent;
    g_version++;
    const bool on = mode != Off && strength_percent > 0;
    if (on) {
        if (!g_tables)
            build_tables();
        // out = in + s * Shift * (in - Simulate * in) = (I + s * Shift * (I - Simulate)) * in
        const double s = strength_percent / 100.0;
        const double* sim = kSimulate[mode];
        const double* shift = kShift[mode];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) {
                double v = r == c ? 1.0 : 0.0;
                for (int k = 0; k < 3; k++)
                    v += s * shift[r * 3 + k] * ((k == c ? 1.0 : 0.0) - sim[k * 3 + c]);
                g_matrix[r * 3 + c] = (float)v;
            }
    }
    g_on = on;
}

unsigned version() { return g_version; }

uint32_t apply(uint32_t argb)
{
    const float r = g_decode[argb >> 16 & 0xFF], g = g_decode[argb >> 8 & 0xFF], b = g_decode[argb & 0xFF];
    const float* m = g_matrix;
    auto encode = [](float v) {
        const int i = (int)(v * (kEncode - 1) + 0.5f);
        return (uint32_t)g_encode[i < 0 ? 0 : i >= kEncode ? kEncode - 1 : i];
    };
    return (argb & 0xFF000000u) | encode(m[0] * r + m[1] * g + m[2] * b) << 16
           | encode(m[3] * r + m[4] * g + m[5] * b) << 8 | encode(m[6] * r + m[7] * g + m[8] * b);
}

const char* name(int mode)
{
    switch (mode) {
    case Protanopia: return "Protanopia";
    case Deuteranopia: return "Deuteranopia";
    case Tritanopia: return "Tritanopia";
    default: return "Off";
    }
}

int parse(const char* word)
{
    std::string w = word;
    for (char& ch : w)
        ch = (char)std::tolower((unsigned char)ch);
    for (int m = 0; m < kModes; m++) {
        std::string n = name(m);
        for (char& ch : n)
            ch = (char)std::tolower((unsigned char)ch);
        if (w == n || (w.size() == 1 && w[0] == '0' + m))
            return m;
    }
    return -1;
}

}  // namespace color_vision
