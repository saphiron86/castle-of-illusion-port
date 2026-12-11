// Boss Rush: the game's options screen gets a BOSS RUSH tick box. See boss_rush.cpp.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Adds the Boss Rush code past the end of the 512 KB ROM and patches the game to use it.
// The caller fixes the header checksum afterwards. Every patch checks the original bytes
// first; on any mismatch nothing is changed and the reason is returned. Returns an empty
// string on success.
std::string apply_boss_rush(std::vector<uint8_t>& rom);

// Co-op (coop.asm, assembled with Boss Rush's code): the patches that run Player 2. Apply after
// apply_boss_rush, which puts the code in place.
std::string apply_coop(std::vector<uint8_t>& rom);

// Time Attack (time_attack.asm, assembled with Boss Rush's code): the HUD's clock. Apply after
// apply_boss_rush; only in the image used while Time Attack is on.
std::string apply_time_attack(std::vector<uint8_t>& rom);

// Nemesis decompression (the game's NemDec, $07FBAE): the tiles at `src`, 32 bytes each, or
// nothing if the data runs past the ROM or holds a code the table doesn't.
std::vector<uint8_t> nemesis_decode(const std::vector<uint8_t>& rom, size_t src);

// A hash of the port's own 68000 code (boss_rush_code.h): save states made in co-op keep it.
uint64_t port_code_hash();
