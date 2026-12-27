#pragma once
#include <cstdint>
#include <cmath>
#include <cstring>

// Only for the format-2 builds (staging3, and public from 8bc760ee0dcf). The format-2 machine owns a shared spec, not
// a stock vehicle controller. Read individual fields so an inaccessible
// neighbouring page never hides a valid end-of-structure drive.
namespace staging3_drive {
struct Layout {
    const char* id;
    uintptr_t specSlot, ready;                       // machine -> spec, the spec's ready byte
    uintptr_t steer, rate, torque, brake, speed, diff, ratio, peak;
    // the other two kinds of drive, [[hydrostatic_drive]] (tracks) and [[wheel_drive]]: `road` is the byte that says the
    // spec has a [[road_drive]]; without one the engine's rated and idle rpm and power and the drive's rimpull and top
    // speed count. All 0: not known for that build, only road drives are found.
    uintptr_t road = 0, rated = 0, idle = 0, rimpull = 0, power = 0, top = 0;
};
// 778e4f870e24 (staging4) and b9b1e6c63227 (staging5): as c0b48cb517ec.
// c0b48cb517ec (staging4): the gearbox block grew 0x38 (0x30 from its ratios on), the drive and the ready byte moved +0xE0.
// 8bc760ee0dcf (public too): the drive moved +0x248 in the spec, the ready byte +0x200, the machine slot +0x240.
// 6b14b4017d86: the spec grew 0xD0 from +0xC00, the machine slot moved to +0x1B30.
// a6b08be93651: the spec grew 0x120 bytes from +0x810 (0x170 from +0x1B40), the machine 0x40 before its slot
// d92831bb5c11 (staging5): the drive moved 0x38 and the ready byte 0x80 on, the engine and gearbox block stayed.
constexpr Layout kLayouts[] = {
    { "2d4db417ddf2", 0x1930, 0x1b80, 0xbc0, 0xbc4, 0xfc, 0xbc8, 0xbcc, 0x1e0, 0x1e4, 0xbe8 },
    { "a6b08be93651", 0x1970, 0x1cf0, 0xce0, 0xce4, 0xfc, 0xce8, 0xcec, 0x1e0, 0x1e4, 0xd08 },
    { "6b14b4017d86", 0x1b30, 0x1dc0, 0xdb0, 0xdb4, 0xfc, 0xdb8, 0xdbc, 0x1e0, 0x1e4, 0xdd8 },
    { "8bc760ee0dcf", 0x1d70, 0x1fc0, 0xff8, 0xffc, 0x100, 0x1000, 0x1004, 0x1f0, 0x1f4, 0x1020, 0x1038, 0x104, 0x108, 0x10c, 0x110, 0x114 },
    { "c0b48cb517ec", 0x1d70, 0x20a0, 0x10d8, 0x10dc, 0x138, 0x10e0, 0x10e4, 0x220, 0x224, 0x1100, 0x1118, 0x13c, 0x140, 0x144, 0x148, 0x14c },
    { "778e4f870e24", 0x1d70, 0x20a0, 0x10d8, 0x10dc, 0x138, 0x10e0, 0x10e4, 0x220, 0x224, 0x1100, 0x1118, 0x13c, 0x140, 0x144, 0x148, 0x14c },
    { "b9b1e6c63227", 0x1d70, 0x20a0, 0x10d8, 0x10dc, 0x138, 0x10e0, 0x10e4, 0x220, 0x224, 0x1100, 0x1118, 0x13c, 0x140, 0x144, 0x148, 0x14c },
    { "d92831bb5c11", 0x1d70, 0x2120, 0x1110, 0x1114, 0x138, 0x1118, 0x111c, 0x220, 0x224, 0x1138, 0x1150, 0x13c, 0x140, 0x144, 0x148, 0x14c },
};
inline const Layout* layout(const char* id) {
    for (const auto& l : kLayouts) if (id && !strcmp(id, l.id)) return &l;
    return nullptr;
}
template<class Reader>
uintptr_t current(const Layout* L, uintptr_t machine, Reader read) {
    uintptr_t p = 0;
    unsigned char ready = 0;
    if (!L || !read(machine + L->specSlot, p) || p < 0x10000 || p > 0x7fffffff0000ull || p % 8 ||
        !read(p + L->ready, ready) || ready != 1) return 0;
    return p;
}
// a tracked or wheel-driven machine: no road drive in its spec, and an engine and a drive within the limits the game's
// own reader sets for these keys (a trailer or an attachment has no rimpull)
template<class Reader>
bool rimpullDrive(const Layout* L, uintptr_t spec, Reader read) {
    unsigned char road = 1;
    if (!L || !spec || !L->road || !read(spec + L->road, road) || road != 0) return false;
    float rated, idle, pull, power, top;
    if (!read(spec + L->rated, rated) || !read(spec + L->idle, idle) || !read(spec + L->rimpull, pull) ||
        !read(spec + L->power, power) || !read(spec + L->top, top)) return false;
    return idle >= 100 && rated > idle && rated <= 10000 && pull >= 1000 && pull <= 2e6f &&
           power >= 1000 && power <= 2e6f && top >= 0.1f && top <= 60;
}
template<class Reader>
uintptr_t lookup(const Layout* L, uintptr_t machine, Reader read) {
    const uintptr_t p = current(L, machine, read);
    if (!p) return 0;
    if (rimpullDrive(L, p, read)) return p;
    float steer, rate, power, stop, top, diff, ratio, peak;
    if (!read(p + L->steer, steer) || !read(p + L->rate, rate) || !read(p + L->torque, power) ||
        !read(p + L->brake, stop) || !read(p + L->speed, top) || !read(p + L->diff, diff) ||
        !read(p + L->ratio, ratio) || !read(p + L->peak, peak)) return 0;
    // Stationary hydraulic auxiliaries and free-standing trailers also
    // declare road_drive. Do not turn their 1 Nm dolly into a powered axle.
    if (!(steer > 0 && steer <= 60 && rate > 0 && rate <= 20 && power >= 50 && power <= 100000 &&
          stop > 0 && stop <= 200000 && top > 0 && top <= 60 && diff > 0 && diff <= 200 &&
          ratio >= 0 && ratio <= 10 && peak > 0 && peak < 1)) return 0;
    return p;
}
}
