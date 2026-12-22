/*
    Copyright 2016-2026 melonDS team

    This file is part of melonDS.

    melonDS is free software: you can redistribute it and/or modify it under
    the terms of the GNU General Public License as published by the Free
    Software Foundation, either version 3 of the License, or (at your option)
    any later version.

    melonDS is distributed in the hope that it will be useful, but WITHOUT ANY
    WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
    FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with melonDS. If not, see http://www.gnu.org/licenses/.
*/

#ifndef ROMPATCH_H
#define ROMPATCH_H

#include <string>
#include <vector>

#include "types.h"

// Applies translation patches to a ROM in memory, so neither the player's ROM file nor
// a patched copy of it is ever written. Knows nothing about files or the frontend.
namespace melonDS::ROMPatch
{

enum class Format
{
    Unknown,
    BPS,        // names the exact ROM it is for, by size and CRC32
    IPS,        // names nothing, and only reaches the first 16 MB
    VCDIFF,     // .xdelta; checks its output per window, if made with checksums
};

/// Largest ROM a patch may produce: the largest DS card.
constexpr u32 MaxOutputSize = 512 * 1024 * 1024;

Format Detect(const u8* patch, size_t len) noexcept;

/// Whether this is an intact BPS patch made for exactly this ROM.
bool BPSMatches(const u8* patch, size_t len, u32 romlen, u32 romcrc) noexcept;

/// Apply a patch of any supported format. On failure returns false with the
/// reason in error, and out must not be used.
bool Apply(const u8* patch, size_t len, const u8* rom, u32 romlen, std::vector<u8>& out, std::string& error);

}

#endif // ROMPATCH_H
