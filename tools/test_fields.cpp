// A session field behind a pointer (build.h, Via): game::At finds it, a small number added moves it, and a pointer that is
// missing or no pointer gives no address at all.
//   cl /std:c++20 /EHsc /DDT_PREVIEW /I src tools\test_fields.cpp src\game.cpp src\build.cpp src\log.cpp src\paths.cpp user32.lib shell32.lib
#include "game.h"
#include "build.h"
#include <cstdio>
namespace game { void PreviewSession(uintptr_t s); }
int main() {
    using namespace game;
    alignas(16) static unsigned char session[0x15000]; alignas(16) static unsigned char account[0x200];
    const uintptr_t s = reinterpret_cast<uintptr_t>(session), a = reinterpret_cast<uintptr_t>(account);
    const uintptr_t balance = Via(0xE058, 0x68), list = Via(0xE058, 0xD0);
    int bad = 0;
    auto want = [&](const char* what, bool ok) { if (!ok) { printf("FAIL %s\n", what); ++bad; } };
    PreviewSession(s);
    double v = 1;
    want("no object: no address", At(s, balance) == 0 && !Read(balance, v) && !Write(balance, 5.0));
    *reinterpret_cast<uintptr_t*>(session + 0xE058) = 0x1234567;                     // not a pointer
    want("odd pointer", At(s, balance) == 0 && !Read(balance, v));
    *reinterpret_cast<uintptr_t*>(session + 0xE058) = a;
    want("address", At(s, balance) == a + 0x68 && At(s, balance + 0x50) == a + 0xB8 && At(s, 0x11870) == s + 0x11870);
    want("write and read", Write(balance, 250.5) && Read(balance, v) && v == 250.5 && *reinterpret_cast<double*>(account + 0x68) == 250.5);
    *reinterpret_cast<uintptr_t*>(account + 0xD0) = 0x10000; *reinterpret_cast<uintptr_t*>(account + 0xD8) = 0x10010;
    uintptr_t be[2]; want("list", ReadList(list, 8, be) && be[0] == 0x10000 && be[1] == 0x10010);
    // staging5's snow: snowfall, melt rate and cover in one object, the air in the site itself
    alignas(16) static unsigned char snow[0x200]; *reinterpret_cast<uintptr_t*>(session + 0x7A8) = reinterpret_cast<uintptr_t>(snow);
    game::Build five{}; five.weather = Via(0x7A8, 0); five.snow_thaw = Via(0x7A8, 0x78); five.air = 0x7B0; five.melt = Via(0x7A8, 0x20);
    want("snow object", At(s, five.weather + 4) == uintptr_t(snow) + 4 && At(s, five.snow_thaw + 4) == uintptr_t(snow) + 0x7C
        && At(s, five.melt_at()) == uintptr_t(snow) + 0x20 && At(s, five.air_at()) == s + 0x7B0);
    game::Build before{}; before.weather = 0x7A8;
    want("weather block", before.air_at() == 0x7B4 && before.melt_at() == 0x7D0);
    // the ground's levels: by the position slot, or the build's own
    game::Build own{}; own.vt_position = 31; own.levels = 0x28; before.vt_position = 31;
    want("ground levels", own.levels_shift() == 0x28 && before.levels_shift() == 0x40 && game::Build{}.levels_shift() == 0);
    // a machine's row in the site, before and from c0b48cb517ec on
    game::Build old{}; old.vt_position = 30;
    want("site row", old.row_x() == 0x24 && old.row_yaw() == 0x30 && own.row_text() && own.row_x() == 0x0C && own.row_yaw() == 0x18);
    printf(bad ? "%d failed\n" : "PASS fields behind a pointer\n", bad);
    return bad;
}
