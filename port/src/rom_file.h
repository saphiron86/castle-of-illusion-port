// The ROM file formats the port reads: a plain ROM (.bin, .gen or .md, the same bytes under
// another name), or a Super Magic Drive copier dump (.smd): a 512-byte header, then the ROM in
// 16 KB blocks, each holding the block's odd bytes first and then its even bytes.
#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rom_file {

constexpr size_t kRomSize = 0x80000;                // the game's 512 KB
constexpr uint32_t kUsCrc32 = 0xBA4E9FD0;           // the US Genesis release (rom/README.md)
constexpr size_t kSmdHeader = 512, kSmdBlock = 0x4000;

// True for the extensions the port looks for in rom/ (in any case).
inline bool known_extension(std::string ext)
{
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return ext == ".bin" || ext == ".gen" || ext == ".md" || ext == ".smd";
}

// True when `rom` starts its header as every Mega Drive ROM does ("SEGA" at $100).
inline bool has_sega_header(const std::vector<uint8_t>& rom)
{
    return rom.size() >= 0x104 && rom[0x100] == 'S' && rom[0x101] == 'E' && rom[0x102] == 'G' && rom[0x103] == 'A';
}

// The file's bytes as the plain 512 KB ROM: a plain one as it is, an .smd dump (a 512-byte
// header and whole 16 KB blocks; its header's marker bytes vary, so the ROM's own header is
// what decides) put back in order. Empty if it is neither.
inline std::vector<uint8_t> to_plain(const std::vector<uint8_t>& data)
{
    if (data.size() == kRomSize)
        return data;
    if (data.size() != kSmdHeader + kRomSize)
        return {};
    std::vector<uint8_t> rom(kRomSize);
    const size_t half = kSmdBlock / 2;
    for (size_t block = 0; block < kRomSize / kSmdBlock; block++) {
        const uint8_t* in = data.data() + kSmdHeader + block * kSmdBlock;
        uint8_t* out = rom.data() + block * kSmdBlock;
        for (size_t i = 0; i < half; i++) {
            out[2 * i] = in[half + i];              // even bytes: the block's second half
            out[2 * i + 1] = in[i];                 // odd bytes: its first half
        }
    }
    return has_sega_header(rom) ? rom : std::vector<uint8_t>();
}

// The same CRC32 as SDL_crc32 and zlib's (so this header needs neither).
inline uint32_t crc32(const std::vector<uint8_t>& data)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (uint8_t byte : data) {
        crc ^= byte;
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

}  // namespace rom_file
