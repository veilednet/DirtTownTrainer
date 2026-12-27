// "Melt it all" on a site whose blocks are behind: the game hands out old cells and brings at most 128 blocks up to date a turn.
//   cl /std:c++20 /EHsc /I src tools\test_snow.cpp
//   test_snow.exe [exe rva]...    also finds the stamps in a game's cell routine
#include "snow_sweep.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
namespace {
    constexpr uint32_t W = 32 * 20, D = 32 * 20, BW = 20, BLOCKS = 400;
    constexpr int kSnow = 7, kSoil = 2;
    struct Cell { unsigned char head[12]; unsigned char id[4]; float th[4]; };
    static_assert(sizeof(Cell) == 32);
    std::vector<Cell> cells(W * D), pool(1024);
    std::vector<uint32_t> have(BLOCKS, 0), want(BLOCKS, 0), one{ 0 };
    std::vector<char> asked(BLOCKS, 0);
    struct List { uint32_t* first; uint32_t* end; uint32_t* cap; };
    std::vector<List> levels(BLOCKS);
    alignas(16) unsigned char ground[0x1000];
    uint32_t Block(uint32_t col) { return col / W / 32 * BW + col % W / 32; }
    void Lay(Cell& c, float m) { c.id[1] = kSnow; c.th[1] = m; }
    unsigned char* At(uintptr_t, uint32_t col) {
        if (have[Block(col)] < want[Block(col)]) asked[Block(col)] = 1;
        return reinterpret_cast<unsigned char*>(&cells[col]);
    }
    void Put(uintptr_t, const int32_t* at, const unsigned char* c) { memcpy(at[1] < 0 ? &cells[at[0]] : &pool[at[2]], c, 32); }
    uintptr_t End(uintptr_t, uintptr_t end, size_t) { return end; }
    void GameTurn() {                                                // the snow that fell lands in the blocks that were asked for
        int n = 0;
        for (uint32_t b = 0; b < BLOCKS && n < 128; ++b) if (asked[b]) {
            asked[b] = 0; ++n; have[b] = want[b];
            for (uint32_t i = 0; i < 1024; ++i) Lay(cells[(b / BW * 32 + i / 32) * W + b % BW * 32 + i % 32], 0.1f);
        }
    }
    void Fresh(bool lag) {
        for (auto& c : cells) { c = {}; c.id[0] = kSoil; c.th[0] = 3; }
        for (auto& c : pool) { c = {}; c.id[0] = kSoil; c.th[0] = 1; Lay(c, 0.2f); }
        for (uint32_t b = 0; b < BLOCKS; ++b) { have[b] = 0; want[b] = lag ? 5 : 0; asked[b] = 0; levels[b] = {}; }
        levels[3] = { one.data(), one.data() + 1, one.data() + 1 };
        *reinterpret_cast<uint32_t*>(ground + 0x9C) = W; *reinterpret_cast<uint32_t*>(ground + 0xA0) = D; *reinterpret_cast<uint32_t*>(ground + 0xA4) = BW;
        *reinterpret_cast<void**>(ground + 0x1F8) = levels.data(); *reinterpret_cast<void**>(ground + 0x230) = pool.data();
        *reinterpret_cast<void**>(ground + 0x858) = have.data(); *reinterpret_cast<void**>(ground + 0x870) = want.data();
    }
    int Left() {
        int n = 0;
        for (auto& c : cells) for (int i = 0; i < 4; ++i) n += c.id[i] == kSnow && c.th[i] > 0;
        for (auto& c : pool) for (int i = 0; i < 4; ++i) n += c.id[i] == kSnow && c.th[i] > 0;
        return n;
    }
}
int main(int argc, char** argv) {
    int bad = 0; auto want1 = [&](const char* what, bool ok) { if (!ok) { printf("FAIL %s\n", what); ++bad; } };
    const uintptr_t g = reinterpret_cast<uintptr_t>(ground);
    snow::Layout at; at.stamps = { 0x858, 0x870 };
    auto run = [&](snow::Layout how, int most) {                     // sweeps until Done, the game takes a turn between two. How many
        int pass = 0;
        for (unsigned long long t = 1000; pass < most; t += 100) {
            double m = 0; uint32_t n = 0, behind = 0; ++pass;
            for (uint32_t c = 0; c < W * D; c += 100000) snow::Sweep(g, how, At, Put, End, c, c + 100000 < W * D ? c + 100000 : W * D, kSnow, m, n, behind);
            if (snow::Done(n, behind, false, t, 0)) return pass;
            GameTurn();
        }
        return pass;
    };
    Fresh(false); for (auto& c : cells) Lay(c, 0.3f);
    want1("laid snow goes, levels too", run(at, 50) < 5 && Left() == 0);
    want1("the soil stays", cells[5].id[0] == kSoil && cells[5].th[0] == 3 && pool[5].id[0] == kSoil && pool[5].th[0] == 1);
    Fresh(true); for (auto& c : pool) c.th[1] = 0;                   // white on screen, no snow in the cells: the bug report
    double m = 0; uint32_t n = 0, behind = 0; snow::Sweep(g, at, At, Put, End, 0, W * D, kSnow, m, n, behind);
    want1("the first look finds no snow, but every block behind", n == 0 && behind == BLOCKS && !snow::Done(n, behind, false, 9999, 0));
    Fresh(true); const int p = run(at, 50);
    want1("snow that was waiting goes too", p < 50 && Left() == 0);
    for (int i = 0; i < 5; ++i) GameTurn();
    want1("and stays away", Left() == 0);
    want1("not done while the weather thaws, or right after", !snow::Done(0, 0, true, 9999, 0) && !snow::Done(0, 0, false, 1400, 1000) && snow::Done(0, 0, false, 1500, 1000));
    unsigned char odd[0x60] = {}; want1("another routine: no stamps", snow::FindStamps(odd).have == 0);
    for (int i = 1; i + 1 < argc; i += 2) {                          // a game's own cell routine, by its address in the file's image
        FILE* f = fopen(argv[i], "rb"); if (!f) { want1(argv[i], false); continue; }
        unsigned char head[0x1000]; fread(head, 1, sizeof head, f);
        const uint32_t rva = uint32_t(strtoul(argv[i + 1], nullptr, 16)), pe = *reinterpret_cast<uint32_t*>(head + 0x3C);
        const int count = *reinterpret_cast<uint16_t*>(head + pe + 6); const unsigned char* s = head + pe + 24 + *reinterpret_cast<uint16_t*>(head + pe + 20);
        unsigned char code[0x60] = {};
        for (int k = 0; k < count; ++k, s += 40) {
            const uint32_t va = *reinterpret_cast<const uint32_t*>(s + 12), raw = *reinterpret_cast<const uint32_t*>(s + 20), size = *reinterpret_cast<const uint32_t*>(s + 16);
            if (rva >= va && rva < va + size) { fseek(f, long(raw + rva - va), SEEK_SET); fread(code, 1, sizeof code, f); }
        }
        fclose(f); const auto st = snow::FindStamps(code);
        printf("%s %x %x\n", argv[i], st.have, st.want); want1(argv[i], st.have != 0);
    }
    printf(bad ? "%d failed\n" : "PASS snow sweep\n", bad);
    return bad;
}
