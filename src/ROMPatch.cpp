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

#include <cstring>

#include "ROMPatch.h"
#include "CRC32.h"

namespace melonDS::ROMPatch
{

namespace
{

// Bounds-checked cursor. A read past the end returns zero and latches Bad, so callers
// check once per instruction rather than once per byte.
struct Reader
{
    const u8* Data;
    size_t Len;
    size_t Pos = 0;
    bool Bad = false;

    bool AtEnd() const { return Pos >= Len; }

    u8 Byte()
    {
        if (Pos >= Len) { Bad = true; return 0; }
        return Data[Pos++];
    }

    u32 BE(int bytes)
    {
        u32 v = 0;
        while (bytes--) v = (v << 8) | Byte();
        return v;
    }

    const u8* Block(u64 n)
    {
        if (n > Len - Pos) { Bad = true; return nullptr; }
        const u8* p = Data + Pos;
        Pos += (size_t)n;
        return p;
    }

    // BPS: little-endian base 128, each continuation adding one so no number has two forms
    u64 BPSNumber()
    {
        u64 v = 0, shift = 1;
        for (int i = 0; i < 9; i++)
        {
            u8 b = Byte();
            v += (b & 0x7F) * shift;
            if (b & 0x80) return v;
            shift <<= 7;
            v += shift;
        }
        Bad = true;
        return 0;
    }

    // VCDIFF: big-endian base 128, high bit set on all but the last byte
    u64 VCDNumber()
    {
        u64 v = 0;
        for (int i = 0; i < 9; i++)
        {
            u8 b = Byte();
            v = (v << 7) | (b & 0x7F);
            if (!(b & 0x80)) return v;
        }
        Bad = true;
        return 0;
    }
};

u32 LE32(const u8* p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

bool Fail(std::string& error, const char* why)
{
    error = why;
    return false;
}

constexpr const char* Damaged = "The patch file is damaged.";
constexpr const char* WrongROM = "This patch was made for a different ROM.";
constexpr const char* TooBig = "The patch would make a ROM larger than any DS card.";

// "BPS1", source size, target size, metadata; then actions; then the CRC32s of the
// source, the target and the patch itself
constexpr size_t BPSFooter = 12;

bool ApplyBPS(const u8* patch, size_t len, const u8* rom, u32 romlen, std::vector<u8>& out, std::string& error)
{
    if (len < 4 + 3 + BPSFooter) return Fail(error, Damaged);
    if (CRC32(patch, (int)(len - 4)) != LE32(&patch[len - 4])) return Fail(error, Damaged);

    Reader r { patch, len - BPSFooter, 4 };
    u64 srcsize = r.BPSNumber();
    u64 dstsize = r.BPSNumber();
    r.Block(r.BPSNumber());         // metadata
    if (r.Bad) return Fail(error, Damaged);

    if (srcsize != romlen || CRC32(rom, (int)romlen) != LE32(&patch[len - 12]))
        return Fail(error, WrongROM);
    if (dstsize > MaxOutputSize) return Fail(error, TooBig);

    out.resize((size_t)dstsize);
    u64 pos = 0;
    s64 srcrel = 0, dstrel = 0;

    while (!r.AtEnd())
    {
        u64 cmd = r.BPSNumber();
        u64 n = (cmd >> 2) + 1;
        if (r.Bad || n > dstsize - pos) return Fail(error, Damaged);

        switch (cmd & 3)
        {
        case 0: // the same place in the source
            if (pos + n > romlen) return Fail(error, Damaged);
            memcpy(&out[pos], &rom[pos], n);
            break;

        case 1: // new bytes from the patch
            {
                const u8* p = r.Block(n);
                if (!p) return Fail(error, Damaged);
                memcpy(&out[pos], p, n);
            }
            break;

        default: // elsewhere in the source, or in what has been written so far
            {
                bool fromsrc = (cmd & 3) == 2;
                s64& rel = fromsrc ? srcrel : dstrel;
                u64 v = r.BPSNumber();
                if (r.Bad || (v >> 1) > MaxOutputSize) return Fail(error, Damaged);
                rel += (v & 1) ? -(s64)(v >> 1) : (s64)(v >> 1);
                if (rel < 0) return Fail(error, Damaged);

                if (fromsrc)
                {
                    if ((u64)rel + n > romlen) return Fail(error, Damaged);
                    memcpy(&out[pos], &rom[rel], n);
                }
                else
                {
                    // may overlap its own output, which repeats a pattern
                    if ((u64)rel >= pos) return Fail(error, Damaged);
                    for (u64 i = 0; i < n; i++) out[pos + i] = out[rel + i];
                }
                rel += n;
            }
            break;
        }
        pos += n;
    }

    if (pos != dstsize || CRC32(out.data(), (int)dstsize) != LE32(&patch[len - 8]))
        return Fail(error, Damaged);
    return true;
}

bool ApplyIPS(const u8* patch, size_t len, const u8* rom, u32 romlen, std::vector<u8>& out, std::string& error)
{
    Reader r { patch, len, 5 };
    out.assign(rom, rom + romlen);

    for (;;)
    {
        u32 offset = r.BE(3);
        if (r.Bad) return Fail(error, Damaged);
        if (offset == 0x454F46)     // "EOF"
        {
            // optional extension: a size to cut the ROM down to
            if (len - r.Pos == 3)
            {
                u32 size = r.BE(3);
                if (size < out.size()) out.resize(size);
            }
            return true;
        }

        u32 n = r.BE(2);
        bool run = (n == 0);
        if (run) n = r.BE(2);
        if (r.Bad) return Fail(error, Damaged);

        if (out.size() < (size_t)offset + n) out.resize((size_t)offset + n);
        if (run)
        {
            u8 v = r.Byte();
            if (n) memset(&out[offset], v, n);
        }
        else if (const u8* p = r.Block(n))
            memcpy(&out[offset], p, n);

        if (r.Bad) return Fail(error, Damaged);
    }
}

// VCDIFF (RFC 3284), with the two additions xdelta3 makes: an application header
// and an Adler-32 of each window.
enum : u8 { VCD_NOOP, VCD_ADD, VCD_RUN, VCD_COPY };

struct VCDInst { u8 Type, Size, Mode; };
struct VCDCode { VCDInst Inst[2]; };
struct VCDTable { VCDCode Code[256]; };

// RFC 3284 section 5.6
VCDTable MakeVCDTable()
{
    VCDTable t {};
    int i = 0;
    auto add = [&](VCDInst a, VCDInst b = {VCD_NOOP, 0, 0}) { t.Code[i++] = {{a, b}}; };

    add({VCD_RUN, 0, 0});
    for (int s = 0; s <= 17; s++) add({VCD_ADD, (u8)s, 0});
    for (int m = 0; m < 9; m++)
    {
        add({VCD_COPY, 0, (u8)m});
        for (int s = 4; s <= 18; s++) add({VCD_COPY, (u8)s, (u8)m});
    }
    for (int m = 0; m < 6; m++)
        for (int a = 1; a <= 4; a++)
            for (int c = 4; c <= 6; c++) add({VCD_ADD, (u8)a, 0}, {VCD_COPY, (u8)c, (u8)m});
    for (int m = 6; m < 9; m++)
        for (int a = 1; a <= 4; a++) add({VCD_ADD, (u8)a, 0}, {VCD_COPY, 4, (u8)m});
    for (int m = 0; m < 9; m++) add({VCD_COPY, 4, (u8)m}, {VCD_ADD, 1, 0});

    return t;
}

u32 Adler32(const u8* data, size_t len)
{
    u32 a = 1, b = 0;
    while (len)
    {
        // the most bytes that cannot overflow b
        size_t n = len < 5552 ? len : 5552;
        len -= n;
        while (n--) { a += *data++; b += a; }
        a %= 65521;
        b %= 65521;
    }
    return (b << 16) | a;
}

bool ApplyVCDIFF(const u8* patch, size_t len, const u8* rom, u32 romlen, std::vector<u8>& out, std::string& error)
{
    static const VCDTable table = MakeVCDTable();

    Reader r { patch, len, 4 };
    u8 hdr = r.Byte();
    if (hdr & 0x01)
        return Fail(error, "This xdelta patch uses secondary compression, which isn't supported.\n"
                           "Remake it with \"xdelta3 -S none\", or as a BPS patch.");
    if (hdr & ~0x04) return Fail(error, "This xdelta patch uses a custom code table, which isn't supported.");
    if (hdr & 0x04) r.Block(r.VCDNumber());
    if (r.Bad) return Fail(error, Damaged);

    out.clear();
    while (!r.AtEnd())
    {
        u8 win = r.Byte();
        if ((win & ~0x07) || (win & 0x03) == 0x03) return Fail(error, Damaged);

        // the window may copy from one segment of the ROM, or of the output so far
        u64 seglen = 0, segpos = 0;
        if (win & 0x03)
        {
            seglen = r.VCDNumber();
            segpos = r.VCDNumber();
            u64 limit = (win & 0x01) ? romlen : out.size();
            if (r.Bad || seglen > limit || segpos > limit - seglen)
                return Fail(error, (win & 0x01) ? WrongROM : Damaged);
        }

        r.VCDNumber();              // length of the rest of the window
        u64 winlen = r.VCDNumber();
        if (r.Byte() != 0) return Fail(error, Damaged);     // per-section compression
        u64 datalen = r.VCDNumber();
        u64 instlen = r.VCDNumber();
        u64 addrlen = r.VCDNumber();
        u32 adler = (win & 0x04) ? r.BE(4) : 0;
        const u8* pdata = r.Block(datalen);
        const u8* pinst = r.Block(instlen);
        const u8* paddr = r.Block(addrlen);
        if (r.Bad) return Fail(error, Damaged);
        if (winlen > MaxOutputSize - out.size()) return Fail(error, TooBig);

        Reader data { pdata, (size_t)datalen };
        Reader inst { pinst, (size_t)instlen };
        Reader addr { paddr, (size_t)addrlen };

        size_t base = out.size();
        out.resize(base + (size_t)winlen);
        const u8* seg = (win & 0x01) ? rom + segpos : out.data() + segpos;
        u64 pos = 0;

        u64 nearaddr[4] {};
        u64 sameaddr[3 * 256] {};
        int nextnear = 0;

        while (!inst.AtEnd())
        {
            const VCDCode& code = table.Code[inst.Byte()];
            for (const VCDInst& in : code.Inst)
            {
                if (in.Type == VCD_NOOP) continue;

                u64 n = in.Size ? in.Size : inst.VCDNumber();
                if (inst.Bad || n > winlen - pos) return Fail(error, Damaged);
                u8* dst = out.data() + base + pos;

                if (in.Type == VCD_ADD)
                {
                    const u8* p = data.Block(n);
                    if (!p) return Fail(error, Damaged);
                    if (n) memcpy(dst, p, n);
                }
                else if (in.Type == VCD_RUN)
                {
                    u8 v = data.Byte();
                    if (data.Bad) return Fail(error, Damaged);
                    if (n) memset(dst, v, n);
                }
                else
                {
                    u64 here = seglen + pos;
                    u64 from;
                    if (in.Mode == 0)      from = addr.VCDNumber();
                    else if (in.Mode == 1) from = here - addr.VCDNumber();
                    else if (in.Mode < 6)  from = nearaddr[in.Mode - 2] + addr.VCDNumber();
                    else                   from = sameaddr[(in.Mode - 6) * 256 + addr.Byte()];
                    if (addr.Bad || from >= here) return Fail(error, Damaged);

                    nearaddr[nextnear] = from;
                    nextnear = (nextnear + 1) & 3;
                    sameaddr[from % (3 * 256)] = from;

                    // a copy can run out of the segment into this window's own output
                    for (u64 i = 0; i < n; i++, from++)
                        dst[i] = (from < seglen) ? seg[from] : out[base + (size_t)(from - seglen)];
                }
                pos += n;
            }
        }

        if (pos != winlen) return Fail(error, Damaged);
        if ((win & 0x04) && Adler32(out.data() + base, (size_t)winlen) != adler)
            return Fail(error, WrongROM);
    }

    return true;
}

}

Format Detect(const u8* patch, size_t len) noexcept
{
    if (len >= 4 && !memcmp(patch, "BPS1", 4)) return Format::BPS;
    if (len >= 5 && !memcmp(patch, "PATCH", 5)) return Format::IPS;
    if (len >= 5 && !memcmp(patch, "\xD6\xC3\xC4\x00", 4)) return Format::VCDIFF;
    return Format::Unknown;
}

bool BPSMatches(const u8* patch, size_t len, u32 romlen, u32 romcrc) noexcept
{
    if (Detect(patch, len) != Format::BPS || len < 4 + 3 + BPSFooter) return false;

    Reader r { patch, len - BPSFooter, 4 };
    return r.BPSNumber() == romlen && !r.Bad
        && LE32(&patch[len - 12]) == romcrc
        && LE32(&patch[len - 4]) == CRC32(patch, (int)(len - 4));
}

bool Apply(const u8* patch, size_t len, const u8* rom, u32 romlen, std::vector<u8>& out, std::string& error)
{
    if (len > MaxOutputSize) return Fail(error, Damaged);

    switch (Detect(patch, len))
    {
    case Format::BPS:    return ApplyBPS(patch, len, rom, romlen, out, error);
    case Format::IPS:    return ApplyIPS(patch, len, rom, romlen, out, error);
    case Format::VCDIFF: return ApplyVCDIFF(patch, len, rom, romlen, out, error);
    default:             return Fail(error, "Not a BPS, IPS or xdelta patch.");
    }
}

}
