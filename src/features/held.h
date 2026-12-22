#pragma once
#include <cstdint>
#include <cmath>
#include <vector>

// For the cards that scale numbers in structs hanging off a machine (engine, hydraulics).
// Those structs are only written while the game still holds them. When the game sends a machine
// back, puts a delivered one down or swaps a part, the old struct is freed and soon holds something
// else (another object, or the trainer's own lists): writing a scaled float there corrupts the heap.
// The game can even give the new machine the old one's address, so the machine pointer alone proves
// nothing; the pointer to each struct, where the machine keeps it, is checked as well.
namespace held {
struct Slot { uintptr_t at, value, base; };   // machine field at `at` held `value`; fields are counted from `base`

// fast check, every frame: one of the slots this struct was found through still points at it
template<class Reader>
bool holds(const std::vector<Slot>& slots, uintptr_t base, Reader read) {
    for (const auto& s : slots) {
        uintptr_t v = 0;
        if (s.base == base && read(s.at, v) && v == s.value) return true;
    }
    return false;
}

// slow check, only when a machine is dropped: is the struct still in use by any machine in the game's
// list right now (its owner, or another machine of the class that shares it)? Only then is it put back.
template<class Reader>
bool referenced(const std::vector<Slot>& slots, uintptr_t base, const std::vector<uintptr_t>& live, uintptr_t span, Reader read) {
    for (uintptr_t m : live)
        for (uintptr_t o = 0; o + 8 <= span; o += 8) {
            uintptr_t v = 0;
            if (!read(m + o, v) || !v) continue;
            for (const auto& s : slots) if (s.base == base && v == s.value) return true;
        }
    return false;
}

// a value the game changed on its own: a new config looks like the stock one; memory that was
// freed and reused for something else (a pointer, a count) does not
inline bool plausible(float now, float stock) {
    return std::isfinite(now) && now > 0 && stock > 0 && now >= stock / 100 && now <= stock * 100;
}
}
