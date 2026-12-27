// Taking the snow out of the ground's cells (features/sky.cpp), apart from the game so tools/test_snow.cpp can run it.
//
// Snow that falls is not written into every cell at once. The site keeps a list of what fell and melted, and each block of
// 32 x 32 columns has a stamp: how far down that list it is. The game brings blocks up to date in the background, at most
// 128 at a time. Its cell routine (build.h cell_at) hands out the OLD cell of a block that is behind and asks for it to be
// brought up to date. So a site can be white while its cells hold no snow: a sweep has to come back until no block is behind.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace snow {
    using CellAt = unsigned char* (*)(uintptr_t ground, uint32_t column);
    using PutCell = void (*)(uintptr_t ground, const int32_t* at, const unsigned char* cell);

    // where the ground keeps the blocks' stamps, and the stamps they should have: u32 a block
    struct Stamps { uint32_t have = 0, want = 0; };

    // read out of the game's cell routine, which compares the two. It has one of two shapes in the builds so far.
    // {0, 0}: another shape, the stamps are not known
    inline Stamps FindStamps(const unsigned char* code) {
        auto at = [&](int i) { uint32_t v; memcpy(&v, code + i, 4); return v; };
        auto is = [&](int i, unsigned char a, unsigned char b, unsigned char c) { return code[i] == a && code[i + 1] == b && code[i + 2] == c; };
        Stamps s;
        if (is(0x03, 0x4C, 0x8B, 0x89) && is(0x26, 0x48, 0x8B, 0x91)) s = { at(0x06), at(0x29) };          // mov r9,[rcx+have] .. mov rdx,[rcx+want]
        else if (is(0x21, 0x48, 0x8B, 0x89) && is(0x2A, 0x49, 0x8B, 0x90)) s = { at(0x24), at(0x2D) };     // mov rcx,[rcx+have] .. mov rdx,[r8+want]
        if (s.have < 0x100 || s.have > 0x4000 || s.want != s.have + 0x18) return {};                       // two lists next to each other
        return s;
    }

    // the cell without its snow layer(s); false when it has none. The other layers keep their order.
    inline bool Unsnow(const unsigned char* in, unsigned char* out, int snow, double& metres) {
        float th[4]; memcpy(th, in + 16, 16);
        bool any = false;
        for (int i = 0; i < 4; ++i) if ((in[12 + i] & 0x1F) == snow && std::isfinite(th[i]) && th[i] > 0) any = true;
        if (!any) return false;
        memcpy(out, in, 32);
        unsigned char ids[4] = {}; float keep[4] = {}; int n = 0;
        for (int i = 0; i < 4; ++i) {
            if ((in[12 + i] & 0x1F) == snow && std::isfinite(th[i]) && th[i] > 0) { metres += th[i]; continue; }
            ids[n] = in[12 + i]; keep[n] = th[i]; ++n;
        }
        memcpy(out + 12, ids, 4); memcpy(out + 16, keep, 16);
        return true;
    }

    // where the ground's lists are (build.h: ground_shift, levels_shift), and its lists' second word as an end address
    struct Layout { uintptr_t fields = 0, levels = 0x1F8, pool = 0x230; Stamps stamps; };
    using ListEnd = uintptr_t (*)(uintptr_t first, uintptr_t end, size_t item);

    // columns [from, to) of the ground: every cell with snow written again without it. Blocks that are behind are left for
    // the next sweep and counted: reading one of their cells is what asks the game to bring them up to date
    inline void Sweep(uintptr_t ground, const Layout& at, CellAt cellAt, PutCell putCell, ListEnd listEnd, uint32_t from, uint32_t to,
                      int snow, double& metres, uint32_t& cells, uint32_t& behind) {
        const uintptr_t g = ground + at.fields;
        const uint32_t w = *reinterpret_cast<uint32_t*>(g + 0x9C), bw = *reinterpret_cast<uint32_t*>(g + 0xA4);
        const uintptr_t levels = *reinterpret_cast<uintptr_t*>(g + at.levels), pool = *reinterpret_cast<uintptr_t*>(g + at.pool);
        const uint32_t* have = nullptr; const uint32_t* want = nullptr;
        if (at.stamps.have) {
            have = *reinterpret_cast<uint32_t**>(ground + at.stamps.have);
            want = *reinterpret_cast<uint32_t**>(ground + at.stamps.want);
        }
        unsigned char cell[32];
        for (uint32_t col = from; col < to; ++col) {
            const uint32_t x = col % w, z = col / w;
            const int32_t local = int32_t(((z & 31) << 5) | (x & 31));
            const uintptr_t blk = uintptr_t(z >> 5) * bw + (x >> 5);
            const unsigned char* c = cellAt(ground, col);
            if (have && want && have[blk] < want[blk]) { if (!local) ++behind; continue; }
            if (c && Unsnow(c, cell, snow, metres)) {
                const int32_t to3[3] = { int32_t(col), -1, local };
                putCell(ground, to3, cell); ++cells;
            }
            if (!levels || !pool) continue;
            const uint32_t* b = *reinterpret_cast<uint32_t**>(levels + blk * 24);
            const uint32_t* e = reinterpret_cast<uint32_t*>(listEnd(uintptr_t(b), *reinterpret_cast<uintptr_t*>(levels + blk * 24 + 8), 4));
            for (int32_t lv = 0; b && b + lv < e && lv < 4096; ++lv) {
                const unsigned char* v = reinterpret_cast<const unsigned char*>(pool + ((uintptr_t(b[lv]) << 10) + uintptr_t(local)) * 32);
                if (Unsnow(v, cell, snow, metres)) {
                    const int32_t to3[3] = { int32_t(col), lv, local };
                    putCell(ground, to3, cell); ++cells;
                }
            }
        }
    }

    // is a finished sweep the last one? Only when it found nothing, no block was behind, and the weather's own thaw had been
    // over for a moment before it began (the blocks hear about a thaw a little later)
    inline bool Done(uint32_t cells, uint32_t behind, bool thawing, unsigned long long passStart, unsigned long long quietSince) {
        return !cells && !behind && !thawing && passStart >= quietSince + 500;
    }
}
