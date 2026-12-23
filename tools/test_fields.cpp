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
    printf(bad ? "%d failed\n" : "PASS fields behind a pointer\n", bad);
    return bad;
}
