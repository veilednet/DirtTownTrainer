// Offline check of src/features/held.h and of the per-frame loop the engine and hydraulics cards run with it:
// a machine sent back and another ordered at the same address, with its parts somewhere new. The old part's
// memory now holds something else (here: a fake tree node); nothing may be written into it.
#include "../src/features/held.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
bool rd(uintptr_t a, uintptr_t& v) { memcpy(&v, (const void*)a, 8); return true; }
float getf(uintptr_t a) { float v; memcpy(&v, (const void*)a, 4); return v; }
void putf(uintptr_t a, float v) { memcpy((void*)a, &v, 4); }

struct Field { uintptr_t addr; float orig, written; uintptr_t base; };
struct Entry { uintptr_t machine, vt; std::vector<held::Slot> slots; std::vector<Field> fields; };
constexpr uintptr_t kSlot = 0xD00, kSpan = 0x1400, kForce = 0x40;

struct Game {                                         // the game's machine list and its objects
    std::vector<uintptr_t> list;
    uintptr_t at(size_t i) const { return i < list.size() ? list[i] : 0; }
};

// what Hydraulics::Tick does: drop what is not held (restore only what a listed machine still uses), then scale
void tick(std::map<size_t, Entry>& found, const Game& g, float mult, int& writes) {
    auto drop = [&](std::map<size_t, Entry>::iterator it) {
        for (auto& f : it->second.fields)
            if (held::referenced(it->second.slots, f.base, g.list, kSpan, rd) && getf(f.addr) == f.written) { putf(f.addr, f.orig); ++writes; }
        return found.erase(it);
    };
    for (auto it = found.begin(); it != found.end();) {
        auto& e = it->second; uintptr_t now = g.at(it->first), vt = 0;
        bool ok = now == e.machine && rd(now, vt) && vt == e.vt;
        for (auto& f : e.fields) ok = ok && held::holds(e.slots, f.base, rd);
        it = ok ? std::next(it) : drop(it);
    }
    for (auto it = found.begin(); it != found.end();) {
        bool gone = false;
        for (auto& f : it->second.fields) {
            float cur = getf(f.addr);
            if (cur != f.written) { if (!held::plausible(cur, f.orig)) { gone = true; break; } f.orig = cur; }
            float want = f.orig * mult;
            if (cur != want) { putf(f.addr, want); ++writes; }
            f.written = want;
        }
        it = gone ? drop(it) : std::next(it);
    }
}

Entry scan(uintptr_t m) {
    uintptr_t p, vt; rd(m + kSlot, p); rd(m, vt);
    Entry e{ m, vt, { { m + kSlot, p, p } }, { { p + kForce, getf(p + kForce), getf(p + kForce), p } } };
    return e;
}
}

int main() {
    alignas(16) static unsigned char dozer[kSpan]{}, partA[0x100]{}, partB[0x100]{}, other[kSpan]{};
    const uintptr_t m = uintptr_t(dozer), a = uintptr_t(partA), b = uintptr_t(partB), vt = 0x140001000;
    memcpy(dozer, &vt, 8); memcpy(dozer + kSlot, &a, 8);
    putf(a + kForce, 180000); putf(b + kForce, 180000);
    Game g; g.list = { m };
    std::map<size_t, Entry> found{ { 0, scan(m) } };
    int writes = 0;
    tick(found, g, 2, writes);
    assert(getf(a + kForce) == 360000 && found.size() == 1);

    // sent back, another ordered: same machine address, its part now at b; a's memory reused for a tree node
    memcpy(dozer + kSlot, &b, 8);
    unsigned char node[0x100]; for (int i = 0; i < 0x100; ++i) node[i] = (unsigned char)(0x29 + i * 7);
    memcpy(partA, node, sizeof node);
    tick(found, g, 2, writes);
    assert(!memcmp(partA, node, sizeof node));            // nothing written into the freed part
    assert(found.empty());
    found[0] = scan(m); tick(found, g, 2, writes);
    assert(getf(b + kForce) == 360000);                   // the new part is found and scaled

    // the slot keeps pointing at memory that was reused: the value there is no setting, so it is dropped unwritten
    memcpy(partB, node, sizeof node);
    tick(found, g, 2, writes);
    assert(!memcmp(partB, node, sizeof node) && found.empty());

    // removed from the list: a part only it used is left alone; a part another machine of its class shares goes back to stock
    putf(b + kForce, 180000); found[0] = scan(m); tick(found, g, 2, writes);
    memcpy(other, &vt, 8); memcpy(other + kSlot + 0x40, &b, 8);
    g.list = { uintptr_t(other) };
    tick(found, g, 2, writes);
    assert(found.empty() && getf(b + kForce) == 180000);
    putf(b + kForce, 360000); found[0] = scan(m); found[0].fields[0].written = 360000; found[0].fields[0].orig = 180000;
    g.list.clear();
    int before = writes; tick(found, g, 2, writes);
    assert(found.empty() && writes == before && getf(b + kForce) == 360000);

    // what a reload by the game looks like is still taken as the new stock value; garbage never is
    assert(held::plausible(170000, 180000) && held::plausible(0.5f, 0.4f));
    float junk; uint32_t bits = 0x080fb629; memcpy(&junk, &bits, 4);
    assert(!held::plausible(junk, 180000) && !held::plausible(0, 0.25f) && !held::plausible(NAN, 1) && !held::plausible(1e30f, 300000));
    puts("PASS no write into a replaced or freed part, shared parts restored, garbage rejected");
}
